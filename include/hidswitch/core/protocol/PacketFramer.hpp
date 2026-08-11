#pragma once

#include "hidswitch/core/protocol/LinkPacket.hpp"
#include "hidswitch/core/protocol/PacketCodec.hpp"
#include "hidswitch/core/protocol/RingBufferReader.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace hidswitch::core::protocol {

/// Recovers packets from the unstructured byte stream arriving on the serial
/// link.
///
/// What arrives is not a sequence of packets. It is a sequence of bytes that
/// usually contains packets: the link has no framing of its own, either board
/// may be reset mid-transmission, and a receiver that starts listening
/// partway through a packet has no way to know it. The framer's job is to find
/// the boundaries again and keep finding them.
///
/// It does that by scanning for the two-byte preamble, attempting a decode from
/// there, and — this is the important part — advancing by a single byte when
/// the decode fails rather than by a whole frame. The preamble is not escaped,
/// so those two bytes occur inside payloads and every such occurrence is a
/// false start; skipping a full frame's worth on each one would step straight
/// over the genuine packet that follows. Advancing by one byte instead
/// guarantees that the next real preamble is found wherever it lies.
class PacketFramer {
public:
    constexpr PacketFramer() noexcept = default;

    /// Frames packets out of `ringStorage`, which some external writer is
    /// filling. The size must be a power of two and at least one frame long.
    explicit PacketFramer(util::Span<const std::byte> ringStorage) noexcept
        : reader_(ringStorage) {}

    /// Returns the next complete, well-formed packet, or nothing when the
    /// bytes received so far do not contain one.
    ///
    /// `writePosition` is how far the writer has filled the ring, which on the
    /// device is read out of the DMA controller. Everything scanned past is
    /// consumed whether or not it turned out to be a packet, so calling this
    /// repeatedly drains the buffer one packet at a time.
    [[nodiscard]] std::optional<LinkPacket> nextPacket(std::size_t writePosition) noexcept;

    /// Discards everything received so far, so that traffic predating the link
    /// being brought up is not mistaken for packets.
    void resynchronise(std::size_t writePosition) noexcept { reader_.skipTo(writePosition); }

    [[nodiscard]] const RingBufferReader& reader() const noexcept { return reader_; }

    /// Bytes thrown away while hunting for a preamble. A steadily climbing
    /// count points at a cable or baud rate problem rather than at software.
    [[nodiscard]] std::uint32_t discardedByteCount() const noexcept { return discardedBytes_; }

    /// Preambles that turned out not to begin a valid packet. These are
    /// expected in small numbers — the byte pair occurs inside payloads — so
    /// the count is only meaningful next to the number of packets accepted.
    [[nodiscard]] std::uint32_t rejectedFrameCount() const noexcept { return rejectedFrames_; }

    /// Packets successfully decoded since start-up.
    [[nodiscard]] std::uint32_t acceptedPacketCount() const noexcept { return acceptedPackets_; }

private:
    RingBufferReader reader_;

    std::uint32_t discardedBytes_ = 0;
    std::uint32_t rejectedFrames_ = 0;
    std::uint32_t acceptedPackets_ = 0;
};

}  // namespace hidswitch::core::protocol
