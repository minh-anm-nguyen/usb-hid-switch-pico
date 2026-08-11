#include "hidswitch/core/protocol/PacketFramer.hpp"

#include "hidswitch/core/protocol/Checksum.hpp"

namespace hidswitch::core::protocol {

std::optional<LinkPacket> PacketFramer::nextPacket(std::size_t writePosition) noexcept {
    if (!reader_.isUsable()) {
        return std::nullopt;
    }

    // A packet cannot be recognised from a partial frame, so scanning stops as
    // soon as fewer than a whole frame's worth of bytes remain. Those bytes are
    // left in place: the rest of the frame is very likely still on its way.
    while (reader_.pendingBytes(writePosition) >= PacketCodec::kFrameSize) {
        if (reader_.peek(0) != PacketCodec::kPreambleFirstByte ||
            reader_.peek(1) != PacketCodec::kPreambleSecondByte) {
            reader_.advance(1);
            ++discardedBytes_;
            continue;
        }

        PacketCodec::Frame frame{};
        for (std::size_t index = 0; index < PacketCodec::kFrameSize; ++index) {
            frame[index] = reader_.peek(index);
        }

        std::optional<LinkPacket> decoded = PacketCodec::decode(util::Span<const std::byte>(frame));

        if (!decoded.has_value()) {
            // A preamble that did not begin a packet. Step forward by one byte
            // rather than by a frame: the two preamble bytes occur inside
            // payloads, so this position was very likely inside a genuine
            // packet whose start lies further back or further ahead. Skipping a
            // whole frame here would step straight over the real one.
            reader_.advance(1);
            ++rejectedFrames_;
            continue;
        }

        reader_.advance(PacketCodec::kFrameSize);
        ++acceptedPackets_;

        return decoded;
    }

    return std::nullopt;
}

}  // namespace hidswitch::core::protocol
