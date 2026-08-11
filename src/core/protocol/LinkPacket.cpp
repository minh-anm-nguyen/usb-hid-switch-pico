#include "hidswitch/core/protocol/LinkPacket.hpp"

#include <algorithm>

namespace hidswitch::core::protocol {

LinkPacket LinkPacket::ofBytes(LinkMessageType type, util::Span<const std::byte> source) noexcept {
    LinkPacket packet(type);

    // Truncate rather than overflow. Callers pass structures whose size is a
    // compile-time fact, so an oversized source is a programming error; but the
    // one place this is fed by a length that came in over the wire is the proxy
    // message, and there the safe reading is "take what fits".
    const std::size_t copied = std::min(source.size(), kPayloadSize);

    for (std::size_t index = 0; index < copied; ++index) {
        packet.payload_[index] = source[index];
    }

    return packet;
}

}  // namespace hidswitch::core::protocol
