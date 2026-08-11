// Covers merging several keyboards into the one report the computer sees.
//
// The case that motivates the whole class is shift held on one keyboard while a
// letter is pressed on another: forwarding whichever report arrived last would
// read as shift having been released, and the letter would come out lower case.

#include <doctest.h>

#include "hidswitch/core/input/KeyboardReport.hpp"
#include "hidswitch/core/input/KeyboardStateAggregator.hpp"

#include <cstdint>

namespace {

using namespace hidswitch::core::input;

constexpr std::uint8_t kKeyA = 0x04;
constexpr std::uint8_t kKeyB = 0x05;
constexpr std::uint8_t kKeyC = 0x06;
constexpr std::uint8_t kKeyD = 0x07;

/// A report holding the given modifiers and keys.
KeyboardReport reportOf(KeyboardModifiers modifiers, std::initializer_list<std::uint8_t> keys) {
    KeyboardReport report;
    report.setModifiers(modifiers);

    for (const std::uint8_t key : keys) {
        report.addKeycode(key);
    }

    return report;
}

}  // namespace

TEST_SUITE("input.keyboard-aggregator") {

TEST_CASE("with one keyboard the combined report is that keyboard's") {
    KeyboardStateAggregator aggregator;

    const KeyboardReport typed = reportOf(KeyboardModifiers(KeyboardModifier::LeftShift), {kKeyA});
    REQUIRE(aggregator.recordLocalKeyboard(0, typed));

    CHECK(aggregator.combined() == typed);
}

TEST_CASE("a modifier held on one keyboard applies to a key from another") {
    // The case the class exists for. Shift on one, the letter on another, and
    // the computer must see both at once.
    KeyboardStateAggregator aggregator;

    aggregator.recordLocalKeyboard(0,
                                   reportOf(KeyboardModifiers(KeyboardModifier::LeftShift), {}));
    aggregator.recordLocalKeyboard(1, reportOf(KeyboardModifiers{}, {kKeyA}));

    const KeyboardReport merged = aggregator.combined();

    CHECK(merged.modifiers().containsAll(KeyboardModifier::LeftShift));
    CHECK(merged.containsKeycode(kKeyA));
}

TEST_CASE("a keyboard on the other board is merged with the local ones") {
    KeyboardStateAggregator aggregator;

    aggregator.recordLocalKeyboard(0, reportOf(KeyboardModifiers(KeyboardModifier::LeftControl),
                                               {kKeyA}));
    aggregator.recordPeerKeyboards(reportOf(KeyboardModifiers(KeyboardModifier::RightAlt), {kKeyB}));

    const KeyboardReport merged = aggregator.combined();

    CHECK(merged.modifiers().containsAll(KeyboardModifier::LeftControl | KeyboardModifier::RightAlt));
    CHECK(merged.containsKeycode(kKeyA));
    CHECK(merged.containsKeycode(kKeyB));
    CHECK(merged.keycodeCount() == 2);
}

TEST_CASE("the same key held on two keyboards takes one slot") {
    KeyboardStateAggregator aggregator;

    aggregator.recordLocalKeyboard(0, reportOf(KeyboardModifiers{}, {kKeyA, kKeyB}));
    aggregator.recordLocalKeyboard(1, reportOf(KeyboardModifiers{}, {kKeyB, kKeyC}));

    const KeyboardReport merged = aggregator.combined();

    CHECK(merged.keycodeCount() == 3);
    CHECK(merged.containsKeycode(kKeyA));
    CHECK(merged.containsKeycode(kKeyB));
    CHECK(merged.containsKeycode(kKeyC));
}

TEST_CASE("recording a new state replaces the previous one for that keyboard") {
    // Reports carry the whole state of a keyboard, not a change to it, so a
    // released key disappears by not being in the next report.
    KeyboardStateAggregator aggregator;

    aggregator.recordLocalKeyboard(0, reportOf(KeyboardModifiers{}, {kKeyA, kKeyB}));
    aggregator.recordLocalKeyboard(0, reportOf(KeyboardModifiers{}, {kKeyA}));

    const KeyboardReport merged = aggregator.combined();

    CHECK(merged.containsKeycode(kKeyA));
    CHECK_FALSE(merged.containsKeycode(kKeyB));
}

TEST_CASE("one keyboard releasing its keys leaves the others alone") {
    KeyboardStateAggregator aggregator;

    aggregator.recordLocalKeyboard(0, reportOf(KeyboardModifiers(KeyboardModifier::LeftShift), {}));
    aggregator.recordLocalKeyboard(1, reportOf(KeyboardModifiers{}, {kKeyA}));

    aggregator.recordLocalKeyboard(1, KeyboardReport{});

    const KeyboardReport merged = aggregator.combined();

    CHECK(merged.modifiers().containsAll(KeyboardModifier::LeftShift));
    CHECK_FALSE(merged.containsKeycode(kKeyA));
}

TEST_CASE("more keys held across keyboards than fit are truncated in a fixed order") {
    // Order only matters in this case, and here it is at least predictable:
    // local keyboards by slot, then the peer.
    KeyboardStateAggregator aggregator;

    aggregator.recordLocalKeyboard(0, reportOf(KeyboardModifiers{}, {0x04, 0x05, 0x06, 0x07}));
    aggregator.recordLocalKeyboard(1, reportOf(KeyboardModifiers{}, {0x08, 0x09, 0x0A}));
    aggregator.recordPeerKeyboards(reportOf(KeyboardModifiers{}, {0x0B}));

    const KeyboardReport merged = aggregator.combined();

    CHECK(merged.keycodeCount() == 6);
    CHECK(merged.containsKeycode(0x04));
    CHECK(merged.containsKeycode(0x09));
    CHECK_FALSE(merged.containsKeycode(0x0A));
    CHECK_FALSE(merged.containsKeycode(0x0B));
}

TEST_CASE("modifiers survive even when the keycode slots are full") {
    // Modifiers occupy their own byte, so a full report never costs a modifier.
    KeyboardStateAggregator aggregator;

    aggregator.recordLocalKeyboard(0, reportOf(KeyboardModifiers{},
                                               {0x04, 0x05, 0x06, 0x07, 0x08, 0x09}));
    aggregator.recordPeerKeyboards(reportOf(KeyboardModifiers(KeyboardModifier::RightGui), {0x0A}));

    const KeyboardReport merged = aggregator.combined();

    CHECK(merged.keycodeCount() == 6);
    CHECK(merged.modifiers().containsAll(KeyboardModifier::RightGui));
}

TEST_CASE("releasing everything empties every source") {
    // What happens when control moves to the other computer. A key still held
    // at that moment would otherwise stay held on the computer being left,
    // which for a modifier is indistinguishable from a broken keyboard.
    KeyboardStateAggregator aggregator;

    aggregator.recordLocalKeyboard(0, reportOf(KeyboardModifiers(KeyboardModifier::LeftAlt),
                                               {kKeyA}));
    aggregator.recordLocalKeyboard(2, reportOf(KeyboardModifiers{}, {kKeyD}));
    aggregator.recordPeerKeyboards(reportOf(KeyboardModifiers{}, {kKeyC}));

    REQUIRE_FALSE(aggregator.isIdle());

    aggregator.releaseAll();

    CHECK(aggregator.isIdle());
    CHECK(aggregator.combined().isEmpty());
    CHECK(aggregator.localKeyboard(0).isEmpty());
    CHECK(aggregator.peerKeyboards().isEmpty());
}

TEST_CASE("a fresh aggregator reports nothing held") {
    const KeyboardStateAggregator aggregator;

    CHECK(aggregator.isIdle());
    CHECK(aggregator.combined().isEmpty());
}

TEST_CASE("an out-of-range slot is refused rather than wrapping") {
    // Wrapping would silently make two devices overwrite each other's state.
    KeyboardStateAggregator aggregator;

    aggregator.recordLocalKeyboard(0, reportOf(KeyboardModifiers{}, {kKeyA}));

    CHECK_FALSE(aggregator.recordLocalKeyboard(KeyboardStateAggregator::kLocalKeyboardCapacity,
                                               reportOf(KeyboardModifiers{}, {kKeyB})));

    CHECK(aggregator.combined().containsKeycode(kKeyA));
    CHECK_FALSE(aggregator.combined().containsKeycode(kKeyB));
}

TEST_CASE("the state recorded for a keyboard can be read back") {
    KeyboardStateAggregator aggregator;
    const KeyboardReport typed = reportOf(KeyboardModifiers(KeyboardModifier::LeftGui), {kKeyC});

    aggregator.recordLocalKeyboard(3, typed);

    CHECK(aggregator.localKeyboard(3) == typed);
    CHECK(aggregator.localKeyboard(0).isEmpty());
}

}  // TEST_SUITE("input.keyboard-aggregator")
