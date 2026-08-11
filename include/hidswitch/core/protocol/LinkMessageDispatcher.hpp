#pragma once

#include "hidswitch/core/protocol/LinkMessageType.hpp"
#include "hidswitch/core/protocol/LinkPacket.hpp"
#include "hidswitch/core/protocol/MessageAdmissionPolicy.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace hidswitch::core::protocol {

/// Routes an arriving packet to whatever was registered to handle its type.
///
/// The original firmware kept a table of type-to-function pairs and walked it
/// on every packet, which meant every handler had to be a free function reading
/// a global. Here a handler is a method on an object, so the state it works on
/// is the state that object owns — and adding a message type means registering
/// one more binding rather than editing a switch that everything else depends
/// on.
///
/// Registration binds a method with its receiver at compile time and stores the
/// pair as a plain function pointer and a context pointer. Nothing is allocated,
/// nothing is virtual, and the indirect call is one load and one branch.
///
/// Dispatch indexes the table directly by type value rather than searching it.
/// The protocol assigns small numbers, so the table is a couple of hundred
/// bytes and the lookup is constant-time regardless of how many handlers exist.
class LinkMessageDispatcher {
public:
    /// One slot per representable message type value.
    static constexpr std::size_t kSlotCount =
        static_cast<std::size_t>(MessageAdmissionPolicy::kHighestRepresentableType) + 1;

    /// The erased form a handler is stored in: what to call, and what to call
    /// it on.
    using HandlerFunction = void (*)(void* receiver, const LinkPacket& packet);

    /// What became of a packet handed to dispatch().
    enum class Outcome {
        /// A handler ran.
        Handled,

        /// The type is one the sending source is not permitted to use. The
        /// packet was discarded without being interpreted.
        NotAdmitted,

        /// Well-formed, permitted, but nothing is registered for it. Normal
        /// when the peer runs a newer build that has messages this one lacks.
        NoHandler,

        /// The type value lies outside the range the protocol assigns.
        TypeOutOfRange,
    };

    constexpr LinkMessageDispatcher() noexcept = default;

    /// Builds a dispatcher that only acts on the types `policy` admits.
    constexpr explicit LinkMessageDispatcher(MessageAdmissionPolicy policy) noexcept
        : admissionPolicy_(policy) {}

    /// Registers a raw handler. Prefer bind(), which removes the casting.
    /// Returns false when the type is out of range; registering over an
    /// existing handler replaces it.
    bool registerHandler(LinkMessageType type, HandlerFunction handler, void* receiver) noexcept;

    /// Registers a method to be invoked on `receiver` for packets of `type`.
    ///
    ///     dispatcher.bind<&InputRouter::onKeyboardReport>(
    ///         LinkMessageType::KeyboardReport, inputRouter);
    ///
    /// The method is a template argument, so the call is resolved during
    /// compilation and no indirection beyond the stored function pointer
    /// remains. `receiver` must outlive the dispatcher, which it does: both are
    /// owned by the composition root for the lifetime of the program.
    template <auto Method, typename Receiver>
    bool bind(LinkMessageType type, Receiver& receiver) noexcept {
        return registerHandler(type, &invokeMethod<Method, Receiver>, &receiver);
    }

    /// Applies the admission policy and, if the packet passes, runs its handler.
    Outcome dispatch(const LinkPacket& packet) noexcept;

    [[nodiscard]] bool hasHandlerFor(LinkMessageType type) const noexcept;

    [[nodiscard]] constexpr const MessageAdmissionPolicy& admissionPolicy() const noexcept {
        return admissionPolicy_;
    }

    /// Packets discarded because the source was not permitted to send them.
    /// Anything other than zero here is worth looking at: it means something
    /// attached over USB tried to reach past the configuration interface.
    [[nodiscard]] std::uint32_t notAdmittedCount() const noexcept { return notAdmittedPackets_; }

    /// Well-formed packets with nothing registered to handle them.
    [[nodiscard]] std::uint32_t unhandledCount() const noexcept { return unhandledPackets_; }

private:
    /// Recovers the receiver's type, erased at registration, and calls the
    /// method on it.
    template <auto Method, typename Receiver>
    static void invokeMethod(void* receiver, const LinkPacket& packet) {
        (static_cast<Receiver*>(receiver)->*Method)(packet);
    }

    struct Slot {
        HandlerFunction handler = nullptr;
        void* receiver = nullptr;
    };

    std::array<Slot, kSlotCount> slots_{};
    MessageAdmissionPolicy admissionPolicy_ = MessageAdmissionPolicy::forPeerBoard();

    std::uint32_t notAdmittedPackets_ = 0;
    std::uint32_t unhandledPackets_ = 0;
};

}  // namespace hidswitch::core::protocol
