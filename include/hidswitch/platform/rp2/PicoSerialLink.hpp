#pragma once

#include "hidswitch/hal/BoardRole.hpp"
#include "hidswitch/hal/ISerialLink.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::platform::rp2 {

/// The cable between the two boards, driven by DMA at both ends.
///
/// Neither direction is serviced by an interrupt, and that is the whole design.
/// At three and a half megabaud a byte arrives every two and a half
/// microseconds; an interrupt per byte would spend most of a core on entering
/// and leaving handlers, on a core that is also running a USB host stack. So:
///
///   * **Receiving** is a DMA channel writing continuously into a ring buffer,
///     restarted forever by a second channel chained to it. Nothing announces
///     that bytes have arrived — the firmware discovers them by asking the DMA
///     controller how far it has got, which is one register read.
///
///   * **Transmitting** is a DMA channel started once per frame. The processor
///     writes twelve bytes into a buffer, points the channel at it, and goes
///     back to what it was doing.
///
/// The ring buffer's size and alignment are tied together by the hardware: the
/// wrapping is done by the DMA controller itself, which can only wrap on a
/// power-of-two boundary that the buffer is also aligned to. Getting either
/// wrong means the writes walk off the end of the buffer into whatever follows
/// it, so both are asserted.
class PicoSerialLink final : public hal::ISerialLink {
public:
    /// Room for eighty-five frames, which is about two milliseconds of the
    /// heaviest traffic the link ever carries. Ample: the receiving loop runs
    /// thousands of times a second.
    static constexpr std::size_t kReceiveBufferSize = 1024;

    /// One frame, rounded up to a power of two.
    static constexpr std::size_t kTransmitBufferSize = 16;

    static_assert((kReceiveBufferSize & (kReceiveBufferSize - 1)) == 0,
                  "the DMA controller can only wrap on a power-of-two boundary");

    /// Brings up the port and both DMA channels.
    ///
    /// The pins depend on which board this is, since the two are wired to
    /// opposite ends of the link. Must be called once, before anything tries to
    /// send or receive.
    void begin(hal::BoardRole role) noexcept;

    [[nodiscard]] bool transmit(util::Span<const std::byte> frame) noexcept override;

    [[nodiscard]] bool isTransmitting() const noexcept override;

    [[nodiscard]] util::Span<const std::byte> receiveBuffer() const noexcept override;

    [[nodiscard]] std::size_t receiveWritePosition() const noexcept override;

private:
    void configureUart(hal::BoardRole role) noexcept;
    void configureTransmitChannel() noexcept;
    void configureReceiveChannels() noexcept;

    /// Channel numbers, held unsigned because that is what every routine that
    /// takes one expects. They are meaningless until isStarted_ is set; the
    /// claim they come from stops the program outright if none is free, so
    /// there is no failed-claim value to represent.
    unsigned transmitChannel_ = 0;

    /// The channel that writes arriving bytes into the ring.
    unsigned receiveChannel_ = 0;

    /// A second channel whose only job is to point the first one back at the
    /// start of the ring when it finishes. The two are chained, so reception
    /// restarts itself forever with no processor involvement at all.
    unsigned receiveRestartChannel_ = 0;

    bool isStarted_ = false;
};

}  // namespace hidswitch::platform::rp2
