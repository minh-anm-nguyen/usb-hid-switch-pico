#pragma once

#include "hidswitch/core/protocol/LinkPacket.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::core::protocol {

/// Which message types a particular source is allowed to send.
///
/// Packets reach this firmware from two places, and they are not equally
/// trusted. The peer board is a peer: it may ask for anything, because it runs
/// the same firmware and is on the other end of a dedicated cable. The computer
/// attached over USB is not: it can send a report to the vendor interface at
/// any moment, and a compromised or merely curious host must not be able to
/// inject keystrokes into the *other* computer through it — which is the whole
/// premise of a hardware switch.
///
/// So the host is admitted only to the configuration subset: reading and
/// writing settings, saving, wiping, rebooting, flashing the status light. The
/// messages that carry input are not on that list and cannot be forged.
///
/// The policy is a bitmask over message type values, which makes it a single
/// word, comparable in one instruction and constructible at compile time.
class MessageAdmissionPolicy {
public:
    /// Type values above this cannot be represented in the mask. The protocol
    /// assigns nothing above it, and a packet claiming such a type is rejected
    /// rather than wrapping around into some other type's permission bit.
    static constexpr std::uint8_t kHighestRepresentableType = 31;

    /// Admits nothing at all.
    constexpr MessageAdmissionPolicy() noexcept = default;

    /// Adds one message type to the admitted set.
    constexpr MessageAdmissionPolicy& allow(LinkMessageType type) noexcept {
        const auto value = static_cast<std::uint8_t>(type);

        if (value <= kHighestRepresentableType) {
            allowedMask_ |= (std::uint32_t{1} << value);
        }

        return *this;
    }

    /// True when a packet of this type may be acted on.
    [[nodiscard]] constexpr bool admits(LinkMessageType type) const noexcept {
        const auto value = static_cast<std::uint8_t>(type);

        if (value > kHighestRepresentableType) {
            return false;
        }

        return (allowedMask_ & (std::uint32_t{1} << value)) != 0;
    }

    /// True when this packet may be acted on, accounting for the proxy message.
    ///
    /// A proxy carries another message inside it so that a host attached to one
    /// board can address the other one. Judging it by its outer type alone
    /// would let the whole protocol through the moment the proxy itself is
    /// admitted, so the message it wraps is judged too.
    [[nodiscard]] bool admitsPacket(const LinkPacket& packet) const noexcept;

    /// The policy for the peer board: every message type this build knows.
    [[nodiscard]] static constexpr MessageAdmissionPolicy forPeerBoard() noexcept {
        MessageAdmissionPolicy policy;
        policy.allowedMask_ = ~std::uint32_t{0};

        // Not a message; a run of zero bytes must never be actionable.
        policy.allowedMask_ &= ~(std::uint32_t{1} << static_cast<std::uint8_t>(LinkMessageType::None));

        return policy;
    }

    /// The policy for the attached computer: configuration only, no input.
    [[nodiscard]] static constexpr MessageAdmissionPolicy forConfigurationEndpoint() noexcept {
        MessageAdmissionPolicy policy;

        policy.allow(LinkMessageType::FlashStatusLed)
            .allow(LinkMessageType::GetConfigurationValue)
            .allow(LinkMessageType::GetAllConfigurationValues)
            .allow(LinkMessageType::SetConfigurationValue)
            .allow(LinkMessageType::WipeConfiguration)
            .allow(LinkMessageType::SaveConfiguration)
            .allow(LinkMessageType::Reboot)
            .allow(LinkMessageType::ProxyToPeer);

        return policy;
    }

    [[nodiscard]] constexpr std::uint32_t admittedMask() const noexcept { return allowedMask_; }

private:
    std::uint32_t allowedMask_ = 0;
};

}  // namespace hidswitch::core::protocol
