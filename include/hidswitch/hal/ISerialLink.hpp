#pragma once

#include "hidswitch/util/Span.hpp"

#include <cstddef>

namespace hidswitch::hal {

/// The cable between the two boards.
///
/// Transmission and reception are shaped differently on purpose, because the
/// hardware treats them differently. Sending is a call: hand over a frame and
/// it goes. Receiving is not, because nothing tells the firmware that bytes
/// have arrived — a DMA channel writes them into a ring buffer continuously and
/// the firmware discovers them by looking. So the interface exposes the buffer
/// and how far the writer has got, and the framer does the rest.
///
/// Pretending reception were a call, by copying bytes out into a queue, would
/// mean an interrupt per byte at three and a half megabaud, on a core that is
/// also running a USB stack.
class ISerialLink {
public:
    ISerialLink() = default;
    ISerialLink(const ISerialLink&) = delete;
    ISerialLink& operator=(const ISerialLink&) = delete;

    virtual ~ISerialLink() = default;

    /// Sends a frame.
    ///
    /// Returns false when the previous send is still in progress, which is the
    /// caller's signal to leave the packet in the queue and try again shortly
    /// rather than to drop it.
    [[nodiscard]] virtual bool transmit(util::Span<const std::byte> frame) noexcept = 0;

    /// True when a send is still in progress.
    [[nodiscard]] virtual bool isTransmitting() const noexcept = 0;

    /// The ring buffer incoming bytes are written into. Its size is fixed and
    /// must be a power of two.
    [[nodiscard]] virtual util::Span<const std::byte> receiveBuffer() const noexcept = 0;

    /// How far into that buffer the writer has got.
    [[nodiscard]] virtual std::size_t receiveWritePosition() const noexcept = 0;

protected:
    ISerialLink(ISerialLink&&) = default;
    ISerialLink& operator=(ISerialLink&&) = default;
};

}  // namespace hidswitch::hal
