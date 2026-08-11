// Covers recognising the key combinations the firmware claims for itself.
//
// Two behaviours here are worth pinning down because getting either wrong is
// only noticeable in use: extra keys held must not prevent a match, and when
// two combinations both match the more specific one must win.

#include <doctest.h>

#include "hidswitch/core/input/HotkeyCombination.hpp"
#include "hidswitch/core/input/HotkeyRegistry.hpp"
#include "hidswitch/core/input/KeyboardReport.hpp"
#include "hidswitch/core/input/Keycode.hpp"

#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace {

using namespace hidswitch::core::input;

/// Stands in for the objects the composition root binds hotkeys to.
class ActionRecorder {
public:
    void toggleOutput() { invoked.push_back("toggle-output"); }

    void lockSwitching() { invoked.push_back("lock-switching"); }

    void enterConfiguration() { invoked.push_back("enter-configuration"); }

    std::vector<std::string> invoked;
};

/// A report with the given modifiers and keys held.
KeyboardReport held(KeyboardModifiers modifiers, std::initializer_list<Keycode> keys = {}) {
    KeyboardReport report;
    report.setModifiers(modifiers);

    for (const Keycode key : keys) {
        report.addKeycode(toValue(key));
    }

    return report;
}

}  // namespace

TEST_SUITE("input.hotkeys") {

TEST_CASE("a bound combination invokes its action when held") {
    ActionRecorder recorder;
    HotkeyRegistry registry;

    REQUIRE(registry.bind<&ActionRecorder::toggleOutput>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::LeftControl))
            .withKey(Keycode::CapsLock),
        recorder, "toggle-output"));

    const auto* match = registry.findMatch(
        held(KeyboardModifiers(KeyboardModifier::LeftControl), {Keycode::CapsLock}));

    REQUIRE(match != nullptr);
    CHECK(match->name() == "toggle-output");

    match->invoke();
    REQUIRE(recorder.invoked.size() == 1);
    CHECK(recorder.invoked[0] == "toggle-output");
}

TEST_CASE("a combination missing one of its keys does not match") {
    ActionRecorder recorder;
    HotkeyRegistry registry;

    registry.bind<&ActionRecorder::toggleOutput>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::LeftControl))
            .withKey(Keycode::CapsLock),
        recorder, "toggle-output");

    SUBCASE("the modifier is absent") {
        CHECK(registry.findMatch(held(KeyboardModifiers{}, {Keycode::CapsLock})) == nullptr);
    }

    SUBCASE("the key is absent") {
        CHECK(registry.findMatch(held(KeyboardModifiers(KeyboardModifier::LeftControl))) == nullptr);
    }

    SUBCASE("nothing at all is held") {
        CHECK(registry.findMatch(KeyboardReport{}) == nullptr);
    }
}

TEST_CASE("extra keys held do not prevent a match") {
    // Insisting on an exact set would mean a hotkey stopped working because a
    // modifier from the previous keystroke had not been released yet.
    ActionRecorder recorder;
    HotkeyRegistry registry;

    registry.bind<&ActionRecorder::toggleOutput>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::LeftControl))
            .withKey(Keycode::CapsLock),
        recorder, "toggle-output");

    const auto* match = registry.findMatch(
        held(KeyboardModifier::LeftControl | KeyboardModifier::LeftShift,
             {Keycode::CapsLock, Keycode::A}));

    REQUIRE(match != nullptr);
    CHECK(match->name() == "toggle-output");
}

TEST_CASE("a combination of modifiers alone is satisfied by holding them") {
    // One of the real hotkeys is exactly this: both right-hand modifiers, no
    // key, which is why the case has to work.
    ActionRecorder recorder;
    HotkeyRegistry registry;

    registry.bind<&ActionRecorder::lockSwitching>(
        HotkeyCombination(KeyboardModifier::RightAlt | KeyboardModifier::RightControl), recorder,
        "slow-mouse", HotkeyOptions{true, true});

    const auto* match = registry.findMatch(
        held(KeyboardModifier::RightAlt | KeyboardModifier::RightControl));

    REQUIRE(match != nullptr);
    CHECK(match->options().passToComputer);
    CHECK(match->options().acknowledgeWithLight);
}

TEST_CASE("the more specific of two matching combinations wins") {
    // Registration order alone would give the wrong answer here: holding right
    // control and pressing K should invoke the combination that names K, not
    // one asking only for right control that happens to be registered first.
    ActionRecorder recorder;
    HotkeyRegistry registry;

    registry.bind<&ActionRecorder::toggleOutput>(
        HotkeyCombination(KeyboardModifier::RightControl | KeyboardModifier::RightAlt), recorder,
        "modifiers-only");
    registry.bind<&ActionRecorder::lockSwitching>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::RightControl)).withKey(Keycode::K),
        recorder, "control-k");

    const auto* match = registry.findMatch(
        held(KeyboardModifier::RightControl | KeyboardModifier::RightAlt, {Keycode::K}));

    REQUIRE(match != nullptr);
    CHECK(match->name() == "control-k");
}

TEST_CASE("between combinations naming the same number of keys, more modifiers wins") {
    ActionRecorder recorder;
    HotkeyRegistry registry;

    registry.bind<&ActionRecorder::toggleOutput>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::LeftControl)).withKey(Keycode::G),
        recorder, "one-modifier");
    registry.bind<&ActionRecorder::lockSwitching>(
        HotkeyCombination(KeyboardModifier::LeftControl | KeyboardModifier::RightShift)
            .withKey(Keycode::G),
        recorder, "two-modifiers");

    const auto* match = registry.findMatch(
        held(KeyboardModifier::LeftControl | KeyboardModifier::RightShift, {Keycode::G}));

    REQUIRE(match != nullptr);
    CHECK(match->name() == "two-modifiers");
}

TEST_CASE("a tie leaves the earlier registration in place") {
    ActionRecorder recorder;
    HotkeyRegistry registry;

    registry.bind<&ActionRecorder::toggleOutput>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::LeftControl)).withKey(Keycode::G),
        recorder, "first");
    registry.bind<&ActionRecorder::lockSwitching>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::LeftControl)).withKey(Keycode::G),
        recorder, "second");

    const auto* match =
        registry.findMatch(held(KeyboardModifiers(KeyboardModifier::LeftControl), {Keycode::G}));

    REQUIRE(match != nullptr);
    CHECK(match->name() == "first");
}

TEST_CASE("a combination naming several keys needs all of them") {
    ActionRecorder recorder;
    HotkeyRegistry registry;

    registry.bind<&ActionRecorder::enterConfiguration>(
        HotkeyCombination(KeyboardModifier::LeftControl | KeyboardModifier::RightShift)
            .withKey(Keycode::C)
            .withKey(Keycode::O),
        recorder, "enter-configuration");

    const auto modifiers = KeyboardModifier::LeftControl | KeyboardModifier::RightShift;

    CHECK(registry.findMatch(held(modifiers, {Keycode::C})) == nullptr);
    CHECK(registry.findMatch(held(modifiers, {Keycode::O})) == nullptr);
    CHECK(registry.findMatch(held(modifiers, {Keycode::C, Keycode::O})) != nullptr);
}

TEST_CASE("a combination requiring nothing is refused") {
    // It would be satisfied by every report — including the empty one sent to
    // release all keys — and would fire continuously.
    ActionRecorder recorder;
    HotkeyRegistry registry;

    CHECK_FALSE(registry.bind<&ActionRecorder::toggleOutput>(HotkeyCombination{}, recorder,
                                                             "matches-everything"));
    CHECK(registry.isEmpty());
    CHECK(registry.findMatch(KeyboardReport{}) == nullptr);
}

TEST_CASE("a full registry refuses further bindings rather than overflowing") {
    ActionRecorder recorder;
    HotkeyRegistry registry;

    for (std::size_t index = 0; index < HotkeyRegistry::kCapacity; ++index) {
        HotkeyCombination combination{KeyboardModifiers(KeyboardModifier::LeftControl)};
        combination.withKey(static_cast<Keycode>(0x04 + index));

        REQUIRE(registry.bind<&ActionRecorder::toggleOutput>(combination, recorder, "filler"));
    }

    CHECK(registry.size() == HotkeyRegistry::kCapacity);
    CHECK_FALSE(registry.bind<&ActionRecorder::toggleOutput>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::RightGui)).withKey(Keycode::Z),
        recorder, "one-too-many"));
}

TEST_CASE("a combination holds no more keys than it has room for") {
    HotkeyCombination combination{KeyboardModifiers(KeyboardModifier::LeftAlt)};

    combination.withKey(Keycode::A).withKey(Keycode::B).withKey(Keycode::C).withKey(Keycode::D);

    CHECK(combination.keycodeCount() == HotkeyCombination::kMaxKeycodes);
    CHECK(combination.keycodeAt(0) == toValue(Keycode::A));
    CHECK(combination.keycodeAt(2) == toValue(Keycode::C));
    CHECK(combination.keycodeAt(9) == 0);
}

TEST_CASE("adding a null keycode changes nothing") {
    HotkeyCombination combination{KeyboardModifiers(KeyboardModifier::LeftAlt)};

    combination.withKey(Keycode::None);

    CHECK(combination.keycodeCount() == 0);
    CHECK(combination.isValid());
}

TEST_CASE("hotkey options default to swallowing the keystroke") {
    // Most hotkeys must not also type into whatever has focus.
    constexpr HotkeyOptions defaults;

    CHECK_FALSE(defaults.passToComputer);
    CHECK_FALSE(defaults.acknowledgeWithLight);
}

TEST_CASE("clearing the registry removes every binding") {
    ActionRecorder recorder;
    HotkeyRegistry registry;

    registry.bind<&ActionRecorder::toggleOutput>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::LeftControl)).withKey(Keycode::A),
        recorder, "one");

    registry.clear();

    CHECK(registry.isEmpty());
    CHECK(registry.findMatch(held(KeyboardModifiers(KeyboardModifier::LeftControl),
                                  {Keycode::A})) == nullptr);
}

}  // TEST_SUITE("input.hotkeys")
