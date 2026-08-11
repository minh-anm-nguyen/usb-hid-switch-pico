#pragma once

#include "hidswitch/core/input/KeyboardReport.hpp"
#include "hidswitch/core/input/Keycode.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace hidswitch::core::input {

/// A set of keys that, held together, means something to the firmware rather
/// than to the computer.
///
/// A combination is satisfied when every key it names is held. Keys the user
/// happens to be holding as well do not prevent a match — insisting on an exact
/// set would mean a hotkey stopped working because a modifier from the previous
/// keystroke had not been released yet.
///
/// A combination that requires nothing would be satisfied by every report,
/// including an empty one, and would fire continuously; such a combination is
/// invalid and the registry refuses it.
class HotkeyCombination {
public:
    /// Keys a combination may name besides its modifiers. Three is more than
    /// any combination here uses and more than is comfortable to hold.
    static constexpr std::size_t kMaxKeycodes = 3;

    constexpr HotkeyCombination() noexcept = default;

    /// A combination requiring these modifiers and nothing else. Useful on its
    /// own — holding both right-hand modifiers is one of the hotkeys.
    constexpr explicit HotkeyCombination(KeyboardModifiers modifiers) noexcept
        : requiredModifiers_(modifiers) {}

    /// Adds a key to those required. Returns the combination so that
    /// definitions read as one expression.
    constexpr HotkeyCombination& withKey(Keycode keycode) noexcept {
        if (keycodeCount_ < kMaxKeycodes && keycode != Keycode::None) {
            requiredKeycodes_[keycodeCount_++] = toValue(keycode);
        }

        return *this;
    }

    [[nodiscard]] constexpr KeyboardModifiers modifiers() const noexcept {
        return requiredModifiers_;
    }

    [[nodiscard]] constexpr std::size_t keycodeCount() const noexcept { return keycodeCount_; }

    [[nodiscard]] constexpr std::uint8_t keycodeAt(std::size_t index) const noexcept {
        return index < keycodeCount_ ? requiredKeycodes_[index] : std::uint8_t{0};
    }

    /// True when the combination asks for anything at all.
    [[nodiscard]] constexpr bool isValid() const noexcept {
        return keycodeCount_ > 0 || !requiredModifiers_.isEmpty();
    }

    /// True when `report` holds everything this combination requires.
    [[nodiscard]] constexpr bool isSatisfiedBy(const KeyboardReport& report) const noexcept {
        if (!isValid()) {
            return false;
        }

        if (!report.modifiers().containsAll(requiredModifiers_)) {
            return false;
        }

        for (std::size_t index = 0; index < keycodeCount_; ++index) {
            if (!report.containsKeycode(requiredKeycodes_[index])) {
                return false;
            }
        }

        return true;
    }

    /// How demanding this combination is, used to choose between two that both
    /// match. Keys weigh more than modifiers, since a combination naming a key
    /// describes the user's intent far more precisely than one naming only
    /// modifiers they may be holding for some other reason.
    [[nodiscard]] constexpr unsigned specificity() const noexcept {
        unsigned modifierCount = 0;
        std::uint8_t bits = requiredModifiers_.raw();

        while (bits != 0) {
            modifierCount += bits & 1U;
            bits = static_cast<std::uint8_t>(bits >> 1U);
        }

        return static_cast<unsigned>(keycodeCount_) * 16U + modifierCount;
    }

private:
    KeyboardModifiers requiredModifiers_;
    std::array<std::uint8_t, kMaxKeycodes> requiredKeycodes_{};
    std::uint8_t keycodeCount_ = 0;
};

}  // namespace hidswitch::core::input
