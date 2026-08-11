#include "hidswitch/platform/rp2/PicoSerialLink.hpp"

#include "hidswitch/platform/rp2/Pinout.hpp"

#include <hardware/dma.h>
#include <hardware/gpio.h>
#include <hardware/uart.h>

#include <cstring>

namespace hidswitch::platform::rp2 {

namespace {

/// Both boards use the first port. They are wired to different pins, but the
/// peripheral behind those pins is the same one.
uart_inst_t* const kPort = uart0;

/// The ring the receive channel writes into.
///
/// Aligned to its own size because the DMA controller wraps by masking the low
/// bits of the address: a buffer that is not aligned would wrap to somewhere
/// other than its own start, and the writes would land in whatever happens to
/// live there.
alignas(PicoSerialLink::kReceiveBufferSize)
    std::uint8_t receiveRing[PicoSerialLink::kReceiveBufferSize];

/// Staging for the frame being sent. The transmit channel reads from here while
/// the processor gets on with something else, so a frame must not be assembled
/// straight over the previous one — which is what isTransmitting() guards.
alignas(4) std::uint8_t transmitStaging[PicoSerialLink::kTransmitBufferSize];

/// The address the restart channel writes back into the receive channel. It
/// needs somewhere to read that address from, and this is it.
const std::uint8_t* const receiveRingAddress = receiveRing;

/// The power of two the receive ring wraps at, expressed as a bit count, which
/// is the form the DMA controller's ring configuration takes.
constexpr std::uint32_t receiveRingBits() {
    std::uint32_t bits = 0;
    std::size_t size = PicoSerialLink::kReceiveBufferSize;

    while (size > 1) {
        size >>= 1U;
        ++bits;
    }

    return bits;
}

}  // namespace

void PicoSerialLink::begin(hal::BoardRole role) noexcept {
    if (isStarted_) {
        return;
    }

    configureUart(role);
    configureTransmitChannel();
    configureReceiveChannels();

    isStarted_ = true;
}

void PicoSerialLink::configureUart(hal::BoardRole role) noexcept {
    uart_init(kPort, serial::kBaudRate);

    // No flow control lines exist between the boards; the link is two wires and
    // a ground.
    uart_set_hw_flow(kPort, false, false);
    uart_set_format(kPort, static_cast<int>(serial::kDataBits),
                    static_cast<int>(serial::kStopBits), UART_PARITY_NONE);

    // The link carries binary frames, not text. Translating line endings would
    // corrupt any payload byte that happened to be a newline.
    uart_set_translate_crlf(kPort, false);

    // The hardware queue absorbs the gap between the DMA controller finishing
    // one burst and starting the next, so nothing is dropped at full rate.
    uart_set_fifo_enabled(kPort, true);

    gpio_set_function(pins::transmitFor(role), GPIO_FUNC_UART);
    gpio_set_function(pins::receiveFor(role), GPIO_FUNC_UART);
}

void PicoSerialLink::configureTransmitChannel() noexcept {
    transmitChannel_ = static_cast<unsigned>(dma_claim_unused_channel(true));

    dma_channel_config config = dma_channel_get_default_config(transmitChannel_);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_8);

    // Walk along the staging buffer, writing every byte to the same register.
    channel_config_set_read_increment(&config, true);
    channel_config_set_write_increment(&config, false);

    // Paced by the port itself, so bytes are handed over exactly as fast as it
    // can send them.
    channel_config_set_dreq(&config, DREQ_UART0_TX);

    // Configured but not started. Each frame starts it explicitly.
    dma_channel_configure(transmitChannel_, &config, &uart0_hw->dr,
                          transmitStaging, 0, false);
}

void PicoSerialLink::configureReceiveChannels() noexcept {
    receiveChannel_ = static_cast<unsigned>(dma_claim_unused_channel(true));
    receiveRestartChannel_ = static_cast<unsigned>(dma_claim_unused_channel(true));

    dma_channel_config receiveConfig = dma_channel_get_default_config(receiveChannel_);
    channel_config_set_transfer_data_size(&receiveConfig, DMA_SIZE_8);

    // Read the same register repeatedly, writing into successive slots of the
    // ring; the controller wraps the write address for us.
    channel_config_set_read_increment(&receiveConfig, false);
    channel_config_set_write_increment(&receiveConfig, true);
    channel_config_set_ring(&receiveConfig, true, receiveRingBits());

    channel_config_set_dreq(&receiveConfig, DREQ_UART0_RX);

    // When the count runs out, hand over to the channel that resets it.
    channel_config_set_chain_to(&receiveConfig, receiveRestartChannel_);

    dma_channel_configure(receiveChannel_, &receiveConfig, receiveRing,
                          &uart0_hw->dr, PicoSerialLink::kReceiveBufferSize, false);

    // The restart channel writes the ring's address into the receive channel's
    // trigger register, which both reloads the destination and starts it going
    // again. Two channels pointing at each other is what makes reception
    // perpetual without the processor ever being told anything.
    dma_channel_config restartConfig = dma_channel_get_default_config(receiveRestartChannel_);
    channel_config_set_transfer_data_size(&restartConfig, DMA_SIZE_32);
    channel_config_set_read_increment(&restartConfig, false);
    channel_config_set_write_increment(&restartConfig, false);

    dma_channel_configure(receiveRestartChannel_, &restartConfig,
                          &dma_hw->ch[receiveChannel_].al2_write_addr_trig, &receiveRingAddress, 1,
                          false);

    dma_channel_start(receiveRestartChannel_);
}

bool PicoSerialLink::transmit(util::Span<const std::byte> frame) noexcept {
    if (!isStarted_ || frame.size() > kTransmitBufferSize) {
        return false;
    }

    // Refused rather than queued, so the caller keeps the packet where it is
    // and offers it again on the next pass. Overwriting the staging buffer
    // while the channel is reading it would send half of one frame and half of
    // another.
    if (isTransmitting()) {
        return false;
    }

    std::memcpy(transmitStaging, frame.data(), frame.size());

    dma_channel_transfer_from_buffer_now(transmitChannel_, transmitStaging,
                                         frame.size());

    return true;
}

bool PicoSerialLink::isTransmitting() const noexcept {
    if (!isStarted_) {
        return false;
    }

    return dma_channel_is_busy(transmitChannel_);
}

util::Span<const std::byte> PicoSerialLink::receiveBuffer() const noexcept {
    return util::Span<const std::byte>(reinterpret_cast<const std::byte*>(receiveRing),
                                       kReceiveBufferSize);
}

std::size_t PicoSerialLink::receiveWritePosition() const noexcept {
    if (!isStarted_) {
        return 0;
    }

    // The controller counts down the transfers remaining, so what is left tells
    // us how far into the ring it has written. One register read, and no
    // synchronisation needed: the value is a single word and reading a slightly
    // stale one only means the newest bytes are seen on the next pass.
    const std::uint32_t remaining =
        dma_channel_hw_addr(receiveChannel_)->transfer_count;

    return (kReceiveBufferSize - remaining) & (kReceiveBufferSize - 1);
}

}  // namespace hidswitch::platform::rp2
