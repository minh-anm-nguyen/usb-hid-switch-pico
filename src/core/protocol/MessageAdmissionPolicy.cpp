#include "hidswitch/core/protocol/MessageAdmissionPolicy.hpp"

namespace hidswitch::core::protocol {

bool MessageAdmissionPolicy::admitsPacket(const LinkPacket& packet) const noexcept {
    if (!admits(packet.type())) {
        return false;
    }

    if (packet.type() != LinkMessageType::ProxyToPeer) {
        return true;
    }

    // A proxy is judged twice: once as itself, and once as the message it
    // carries. Without the second check, admitting the proxy would admit the
    // entire protocol through it, which is precisely the hole the policy is
    // there to close.
    const auto wrappedType = static_cast<LinkMessageType>(packet.byteAt(0));

    // A proxy wrapping a proxy is refused outright rather than unwrapped
    // recursively. There is no legitimate use for it, and allowing it would
    // make the depth of the check a function of attacker-supplied data.
    if (wrappedType == LinkMessageType::ProxyToPeer) {
        return false;
    }

    return admits(wrappedType);
}

}  // namespace hidswitch::core::protocol
