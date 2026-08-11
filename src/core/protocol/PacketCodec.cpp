#include "hidswitch/core/protocol/PacketCodec.hpp"

#include "hidswitch/core/protocol/Checksum.hpp"

namespace hidswitch::core::protocol {

PacketCodec::Frame PacketCodec::encode(const LinkPacket& packet) noexcept {
    Frame frame{};
    const bool encoded = encodeInto(packet, util::Span<std::byte>(frame));

    // The destination is a Frame, so it is exactly the right size by
    // construction and this can only fail if the two ever disagree.
    static_cast<void>(encoded);

    return frame;
}

bool PacketCodec::encodeInto(const LinkPacket& packet, util::Span<std::byte> destination) noexcept {
    if (destination.size() < kFrameSize) {
        return false;
    }

    destination[0] = kPreambleFirstByte;
    destination[1] = kPreambleSecondByte;
    destination[kTypeOffset] = static_cast<std::byte>(packet.type());

    const util::Span<const std::byte> payload = packet.payload();

    for (std::size_t index = 0; index < LinkPacket::kPayloadSize; ++index) {
        destination[kPayloadOffset + index] = payload[index];
    }

    // The parity covers the payload only, not the type byte. That is how the
    // original defines it, and the format cannot be improved on without
    // breaking boards already in the field.
    destination[kChecksumOffset] = xorChecksum(payload);

    return true;
}

std::optional<LinkPacket> PacketCodec::decode(util::Span<const std::byte> frame) noexcept {
    if (frame.size() < kFrameSize) {
        return std::nullopt;
    }

    if (!startsWithPreamble(frame)) {
        return std::nullopt;
    }

    const util::Span<const std::byte> payload = frame.subspan(kPayloadOffset,
                                                              LinkPacket::kPayloadSize);

    if (xorChecksum(payload) != frame[kChecksumOffset]) {
        return std::nullopt;
    }

    // The type byte is taken as-is, including values this build has no name
    // for. Rejecting unknown types here would conflate "corrupt" with "newer
    // than us"; the dispatcher decides what to do with a type it cannot handle.
    const auto type = static_cast<LinkMessageType>(frame[kTypeOffset]);

    return LinkPacket::ofBytes(type, payload);
}

}  // namespace hidswitch::core::protocol
