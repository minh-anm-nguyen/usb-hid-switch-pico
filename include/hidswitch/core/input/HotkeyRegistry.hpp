#pragma once

#include "hidswitch/core/input/HotkeyCombination.hpp"
#include "hidswitch/core/input/KeyboardReport.hpp"
#include "hidswitch/util/StaticVector.hpp"

#include <cstddef>
#include <string_view>

namespace hidswitch::core::input {

/// What should happen alongside a hotkey's own action.
struct HotkeyOptions {
    /// True when the keystroke should also reach the computer.
    ///
    /// Most hotkeys swallow their keys: pressing the switch combination should
    /// not also type into whatever has focus. A few are modifier-only
    /// combinations that the user is plausibly holding for some other reason
    /// too, and those pass through.
    bool passToComputer = false;

    /// True when the status light should blink to confirm the press.
    ///
    /// Worth having for anything with no visible effect on either screen —
    /// toggling the switch lock changes nothing the user can see, so without
    /// the blink there is no way to tell whether it registered.
    bool acknowledgeWithLight = false;
};

/// The hotkeys the firmware responds to, and what each one does.
///
/// A hotkey is a command: a combination bound to a method on the object that
/// carries out the action. Binding happens at start-up, in one place, so the
/// full set of key combinations the device claims can be read at a glance
/// rather than reconstructed from handlers scattered across the codebase.
///
/// When two combinations both match, the more specific one wins rather than
/// whichever was registered first. Holding right control and pressing K should
/// invoke the combination that names K, not one that asks only for right
/// control and happens to appear earlier in the table. Ties fall back to
/// registration order.
class HotkeyRegistry {
public:
    /// Combinations the registry holds.
    static constexpr std::size_t kCapacity = 24;

    /// The erased form of a hotkey's action: what to call, and on what.
    using ActionFunction = void (*)(void* receiver);

    class Binding {
    public:
        constexpr Binding() noexcept = default;

        constexpr Binding(HotkeyCombination combination, HotkeyOptions options,
                          ActionFunction action, void* receiver, std::string_view name) noexcept
            : combination_(combination),
              options_(options),
              action_(action),
              receiver_(receiver),
              name_(name) {}

        [[nodiscard]] constexpr const HotkeyCombination& combination() const noexcept {
            return combination_;
        }

        [[nodiscard]] constexpr const HotkeyOptions& options() const noexcept { return options_; }

        /// A name for diagnostics and for the tests that assert which
        /// combination fired.
        [[nodiscard]] constexpr std::string_view name() const noexcept { return name_; }

        /// Runs the bound action.
        void invoke() const {
            if (action_ != nullptr) {
                action_(receiver_);
            }
        }

    private:
        HotkeyCombination combination_;
        HotkeyOptions options_;
        ActionFunction action_ = nullptr;
        void* receiver_ = nullptr;
        std::string_view name_;
    };

    HotkeyRegistry() = default;

    /// Binds a combination to a method on `receiver`.
    ///
    ///     registry.bind<&OutputSwitcher::toggleActiveOutput>(
    ///         HotkeyCombination(KeyboardModifier::LeftControl).withKey(Keycode::CapsLock),
    ///         outputSwitcher, "toggle-output");
    ///
    /// Returns false when the combination requires nothing — such a combination
    /// would match every report including an empty one and fire continuously —
    /// or when the registry is full.
    ///
    /// `receiver` must outlive the registry, which it does: both are owned by
    /// the composition root for the lifetime of the program.
    template <auto Method, typename Receiver>
    bool bind(HotkeyCombination combination, Receiver& receiver, std::string_view name,
              HotkeyOptions options = {}) noexcept {
        return add(combination, options, &invokeMethod<Method, Receiver>, &receiver, name);
    }

    /// The most specific binding satisfied by `report`, or nullptr when none is.
    [[nodiscard]] const Binding* findMatch(const KeyboardReport& report) const noexcept;

    [[nodiscard]] std::size_t size() const noexcept { return bindings_.size(); }

    [[nodiscard]] bool isEmpty() const noexcept { return bindings_.empty(); }

    void clear() noexcept { bindings_.clear(); }

private:
    bool add(HotkeyCombination combination, HotkeyOptions options, ActionFunction action,
             void* receiver, std::string_view name) noexcept;

    template <auto Method, typename Receiver>
    static void invokeMethod(void* receiver) {
        (static_cast<Receiver*>(receiver)->*Method)();
    }

    util::StaticVector<Binding, kCapacity> bindings_;
};

}  // namespace hidswitch::core::input
