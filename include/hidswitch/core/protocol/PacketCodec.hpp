#pragma once

#include "hidswitch/core/protocol/LinkPacket.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace hidswitch::core::protocol {

/// Converts packets to and from the twelve bytes that travel on the wire.
///
/// The frame layout, which compatibility with boards already in the field fixes
/// exactly:
///
///     offset  0   1   2      3 .. 10      11
///            AA  55  type    payload    parity
///
/// The two-byte preamble is what makes resynchronisation possible. There is no
/// flow control on this link and no framing below it, so a receiver that has
/// lost its place recovers by scanning byte by byte for 0xAA 0x55 and trying to
/// decode from there. The parity byte then rejects the false positives, which
/// is the other half of the job: 0xAA 0x55 can and does occur inside a payload.
///
/// Encoding and decoding are pure functions of their input — no state, no
/// buffers of their own, nothing to reset. Everything about where the bytes
/// came from belongs to PacketFramer, and everything about what they mean
/// belongs to the message handlers.
class PacketCodec {
public:
    static constexpr std::byte kPreambleFirstByte{0xAA};
    static constexpr std::byte kPreambleSecondByte{0x55};

    /// Bytes of preamble ahead of every frame.
    static constexpr std::size_t kPreambleSize = 2;

    /// Total bytes on the wire per packet: preamble, type, payload, parity.
    static constexpr std::size_t kFrameSize = kPreambleSize + 1 + LinkPacket::kPayloadSize + 1;

    /// Offset of the message type within a frame.
    static constexpr std::size_t kTypeOffset = kPreambleSize;

    /// Offset of the first payload byte within a frame.
    static constexpr std::size_t kPayloadOffset = kTypeOffset + 1;

    /// Offset of the parity byte within a frame.
    static constexpr std::size_t kChecksumOffset = kPayloadOffset + LinkPacket::kPayloadSize;

    using Frame = std::array<std::byte, kFrameSize>;

    /// Serialises a packet into a complete frame.
    [[nodiscard]] static Frame encode(const LinkPacket& packet) noexcept;

    /// Serialises a packet into caller-provided storage, which is how the
    /// transmit path writes straight into the DMA buffer. Returns false without
    /// writing anything when the destination is too small.
    [[nodiscard]] static bool encodeInto(const LinkPacket& packet,
                                         util::Span<std::byte> destination) noexcept;

    /// Recovers a packet from a frame.
    ///
    /// Returns nothing when the frame is too short, when the preamble is not
    /// where it should be, or when the parity byte disagrees with the payload.
    /// Every one of those means the bytes are not a packet, and the caller's
    /// only correct response is to resume scanning — which is why this reports
    /// failure as an absent value rather than as a partially filled packet.
    [[nodiscard]] static std::optional<LinkPacket> decode(util::Span<const std::byte> frame) noexcept;

    /// True when a frame opens with the preamble. Split out because the framer
    /// tests this at every byte offset while scanning, long before it has
    /// enough bytes to attempt a full decode.
    [[nodiscard]] static constexpr bool startsWithPreamble(util::Span<const std::byte> data) noexcept {
        return data.size() >= kPreambleSize && data[0] == kPreambleFirstByte &&
               data[1] == kPreambleSecondByte;
    }
};

}  // namespace hidswitch::core::protocol
