#pragma once

#include "hidswitch/util/Span.hpp"

#include <cstddef>

namespace hidswitch::core::protocol {

/// Reads out of a circular buffer that something else is filling.
///
/// On the device that something else is a DMA channel copying bytes straight
/// from the serial port, with no interrupt and no notification: it simply
/// writes, wraps, and keeps going. The reader therefore never learns how much
/// has arrived from the buffer itself — the caller supplies the writer's
/// current position, read from the DMA controller, on every query.
///
/// Keeping that position an argument rather than a member is what makes this
/// class testable at all. A test drives it by passing positions directly, with
/// no hardware involved and no interface to fake.
///
/// The capacity must be a power of two. Wrapping then costs a bitwise and
/// instead of a division, which matters on a part with no divider and a link
/// running at three and a half megabaud.
class RingBufferReader {
public:
    constexpr RingBufferReader() noexcept = default;

    /// Views `storage` as a ring. When the size is not a power of two the
    /// reader is left unusable rather than silently mis-wrapping, which would
    /// corrupt every packet instead of failing where it can be noticed.
    explicit RingBufferReader(util::Span<const std::byte> storage) noexcept;

    /// True when the reader was given usable storage.
    [[nodiscard]] constexpr bool isUsable() const noexcept { return !storage_.empty(); }

    [[nodiscard]] constexpr std::size_t capacity() const noexcept { return storage_.size(); }

    /// Where reading will resume, as an index into the storage.
    [[nodiscard]] constexpr std::size_t readPosition() const noexcept { return readPosition_; }

    /// How many bytes lie between the read position and `writePosition`.
    ///
    /// A ring with no separate count cannot tell a completely full buffer from
    /// an empty one, and this one does not try: the writer never stops, so a
    /// reader that has fallen a whole lap behind has already lost data and the
    /// distinction has no answer worth acting on. Falling behind is prevented
    /// by servicing the buffer often enough, not by detecting it afterwards.
    [[nodiscard]] constexpr std::size_t pendingBytes(std::size_t writePosition) const noexcept {
        return (writePosition - readPosition_) & mask_;
    }

    /// The byte `offset` positions ahead of the read position, without
    /// consuming anything.
    [[nodiscard]] constexpr std::byte peek(std::size_t offset) const noexcept {
        return storage_[(readPosition_ + offset) & mask_];
    }

    /// Moves the read position forward, wrapping as needed.
    constexpr void advance(std::size_t count) noexcept {
        readPosition_ = (readPosition_ + count) & mask_;
    }

    /// Copies the next `destination.size()` bytes out and consumes them.
    void consumeInto(util::Span<std::byte> destination) noexcept;

    /// Places the read position at `writePosition`, abandoning everything not
    /// yet consumed. Used when starting up, so that whatever the buffer held
    /// before the link was configured is not mistaken for traffic.
    constexpr void skipTo(std::size_t writePosition) noexcept {
        readPosition_ = writePosition & mask_;
    }

private:
    util::Span<const std::byte> storage_;

    /// One less than the capacity, so `index & mask_` wraps. Zero when the
    /// reader is unusable, which keeps every access in bounds regardless.
    std::size_t mask_ = 0;

    std::size_t readPosition_ = 0;
};

}  // namespace hidswitch::core::protocol
