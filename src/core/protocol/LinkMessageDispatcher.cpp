#include "hidswitch/core/protocol/LinkMessageDispatcher.hpp"

namespace hidswitch::core::protocol {

namespace {

/// The slot a message type occupies, or nothing when it has none.
[[nodiscard]] constexpr bool slotIndexOf(LinkMessageType type, std::size_t& index) noexcept {
    const auto value = static_cast<std::uint8_t>(type);

    if (value >= LinkMessageDispatcher::kSlotCount) {
        return false;
    }

    index = value;
    return true;
}

}  // namespace

bool LinkMessageDispatcher::registerHandler(LinkMessageType type, HandlerFunction handler,
                                            void* receiver) noexcept {
    std::size_t index = 0;

    if (!slotIndexOf(type, index)) {
        return false;
    }

    slots_[index] = Slot{handler, receiver};
    return true;
}

bool LinkMessageDispatcher::hasHandlerFor(LinkMessageType type) const noexcept {
    std::size_t index = 0;

    if (!slotIndexOf(type, index)) {
        return false;
    }

    return slots_[index].handler != nullptr;
}

LinkMessageDispatcher::Outcome LinkMessageDispatcher::dispatch(const LinkPacket& packet) noexcept {
    std::size_t index = 0;

    if (!slotIndexOf(packet.type(), index)) {
        return Outcome::TypeOutOfRange;
    }

    // Admission is checked before the handler is even looked up, so that an
    // impermissible packet is never interpreted at all — not merely not acted
    // on.
    if (!admissionPolicy_.admitsPacket(packet)) {
        ++notAdmittedPackets_;
        return Outcome::NotAdmitted;
    }

    const Slot& slot = slots_[index];

    if (slot.handler == nullptr) {
        // Expected whenever the peer runs a newer build. Counted rather than
        // treated as an error: the link stays usable for everything both sides
        // do understand.
        ++unhandledPackets_;
        return Outcome::NoHandler;
    }

    slot.handler(slot.receiver, packet);
    return Outcome::Handled;
}

}  // namespace hidswitch::core::protocol
