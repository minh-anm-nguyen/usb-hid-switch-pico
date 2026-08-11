#pragma once

#include "hidswitch/core/input/KeyboardReport.hpp"

#include <array>
#include <cstddef>

namespace hidswitch::core::input {

/// Merges every keyboard's state into the single report the computer sees.
///
/// The computer is attached to one USB keyboard — the one this firmware
/// pretends to be — while the keys reaching it may come from several real ones
/// at once. A wireless receiver presents two keyboards through one port. A
/// keyboard plugged into the other board sends its state across the serial
/// link. Someone holding shift on one and pressing a letter on another expects
/// a capital letter.
///
/// Forwarding whichever report arrived last would break that: the report from
/// keyboard A says nothing about the shift key held on keyboard B, so it reads
/// as shift having been released. Every source's latest state is therefore kept
/// separately, and what goes to the computer is their union.
///
/// Merging is order-dependent only when more keys are held than a report can
/// carry. Sources are always visited in the same order — local keyboards by
/// slot, then the peer — so the keys that get dropped in that case are at least
/// predictable rather than dependent on which report happened to arrive last.
class KeyboardStateAggregator {
public:
    /// Locally attached keyboards tracked at once. One port can present several
    /// through a hub or a wireless receiver.
    static constexpr std::size_t kLocalKeyboardCapacity = 4;

    KeyboardStateAggregator() = default;

    /// Records the latest report from the locally attached keyboard in `slot`.
    ///
    /// Out-of-range slots are ignored rather than wrapping onto another
    /// keyboard's state, which would make two devices interfere with each
    /// other. Returns false in that case.
    bool recordLocalKeyboard(std::size_t slot, const KeyboardReport& report) noexcept;

    /// Records the state the other board sent, which is itself already the
    /// union of every keyboard attached over there.
    void recordPeerKeyboards(const KeyboardReport& report) noexcept;

    /// The union of every recorded state: modifiers combined, keycodes merged
    /// without duplicates, truncated to what one report can carry.
    [[nodiscard]] KeyboardReport combined() const noexcept;

    /// The state most recently recorded for `slot`, or an empty report.
    [[nodiscard]] const KeyboardReport& localKeyboard(std::size_t slot) const noexcept;

    /// The state most recently recorded for the peer board.
    [[nodiscard]] const KeyboardReport& peerKeyboards() const noexcept { return peerState_; }

    /// Forgets every held key everywhere.
    ///
    /// Called when control moves to the other computer. Without it, a key held
    /// at the moment of the switch stays held on the computer being left —
    /// which, for a modifier, is indistinguishable from a broken keyboard.
    void releaseAll() noexcept;

    /// True when nothing is held on any source.
    [[nodiscard]] bool isIdle() const noexcept;

private:
    std::array<KeyboardReport, kLocalKeyboardCapacity> localStates_{};
    KeyboardReport peerState_;
};

}  // namespace hidswitch::core::input
