// Covers the rule that decides what pressing against a screen edge does.
//
// The arrangement it encodes is the heart of the device and not self-evident,
// so the cases are laid out against the picture it implements:
//
//        .---------.    .---------.  |  .---------.    .---------.
//       ||   B2    ||  ||   B1    || | ||   A1    ||  ||   A2    ||
//        '---------'    '---------'  |  '---------'    '---------'
//                                 border
//
// Computer B sits on the left, computer A on the right, and screen index 1 is
// always the one touching the border.

#include <doctest.h>

#include "hidswitch/core/input/ScreenGeometry.hpp"
#include "hidswitch/core/switching/ScreenLayout.hpp"
#include "hidswitch/core/switching/ScreenSwitchArbiter.hpp"

#include <cstdint>
#include <initializer_list>

namespace {

using namespace hidswitch::core::switching;
using hidswitch::core::input::kMaximumScreenCoordinate;
using hidswitch::core::input::kMinimumScreenCoordinate;
using hidswitch::core::input::ScreenEdge;

/// The computer on the right of the pair, with `screens` desktops, currently on
/// the one `index` places out from the border.
ScreenLayout rightHandComputer(std::uint32_t screens = 1, std::uint32_t index = 1) {
    ScreenLayout layout;
    layout.side = ScreenEdge::Right;
    layout.screenCount = screens;
    layout.activeScreenIndex = index;
    return layout;
}

/// The computer on the left of the pair.
ScreenLayout leftHandComputer(std::uint32_t screens = 1, std::uint32_t index = 1) {
    ScreenLayout layout;
    layout.side = ScreenEdge::Left;
    layout.screenCount = screens;
    layout.activeScreenIndex = index;
    return layout;
}

constexpr ScreenSwitchArbiter::Conditions kNothingBlocking{};

}  // namespace

TEST_SUITE("switching.arbiter") {

TEST_CASE("reaching the border hands control to the other computer") {
    // The right-hand computer's pointer pushed left is pushed towards the
    // border, and there is nothing between it and the other machine.
    const auto decision =
        ScreenSwitchArbiter::decide(rightHandComputer(), ScreenEdge::Left, kNothingBlocking);

    CHECK(decision.kind == SwitchDecision::Kind::ChangeComputer);
    CHECK(decision.direction == ScreenEdge::Left);
}

TEST_CASE("the mirror image works the same way") {
    const auto decision =
        ScreenSwitchArbiter::decide(leftHandComputer(), ScreenEdge::Right, kNothingBlocking);

    CHECK(decision.kind == SwitchDecision::Kind::ChangeComputer);
    CHECK(decision.direction == ScreenEdge::Right);
}

TEST_CASE("pushing away from the border with nowhere to go does nothing") {
    // A single-screen computer has no desktop further out, so the pointer just
    // stops at the outer edge.
    const auto decision =
        ScreenSwitchArbiter::decide(rightHandComputer(), ScreenEdge::Right, kNothingBlocking);

    CHECK(decision.kind == SwitchDecision::Kind::Stay);
    CHECK_FALSE(decision.changesAnything());
}

TEST_CASE("pushing away from the border moves to the next desktop out") {
    const auto decision = ScreenSwitchArbiter::decide(rightHandComputer(3, 1), ScreenEdge::Right,
                                                      kNothingBlocking);

    CHECK(decision.kind == SwitchDecision::Kind::ChangeVirtualDesktop);
    CHECK(decision.targetScreenIndex == 2);
    CHECK(decision.direction == ScreenEdge::Right);
}

TEST_CASE("pushing towards the border from an outer desktop moves inwards") {
    const auto decision = ScreenSwitchArbiter::decide(rightHandComputer(3, 3), ScreenEdge::Left,
                                                      kNothingBlocking);

    CHECK(decision.kind == SwitchDecision::Kind::ChangeVirtualDesktop);
    CHECK(decision.targetScreenIndex == 2);
}

TEST_CASE("the last desktop out is the end of the line") {
    const auto decision = ScreenSwitchArbiter::decide(rightHandComputer(3, 3), ScreenEdge::Right,
                                                      kNothingBlocking);

    CHECK(decision.kind == SwitchDecision::Kind::Stay);
}

TEST_CASE("control changes hands only from the screen touching the border") {
    // Two desktops away, pushing towards the border walks in one screen at a
    // time rather than jumping straight across.
    const auto fromOuter = ScreenSwitchArbiter::decide(rightHandComputer(2, 2), ScreenEdge::Left,
                                                       kNothingBlocking);
    const auto fromBorder = ScreenSwitchArbiter::decide(rightHandComputer(2, 1), ScreenEdge::Left,
                                                        kNothingBlocking);

    CHECK(fromOuter.kind == SwitchDecision::Kind::ChangeVirtualDesktop);
    CHECK(fromBorder.kind == SwitchDecision::Kind::ChangeComputer);
}

TEST_CASE("a held mouse button blocks the change of computer") {
    // Dragging something to the edge of the screen is ordinary, and switching
    // mid-drag drops whatever was being dragged.
    ScreenSwitchArbiter::Conditions dragging;
    dragging.mouseButtonHeld = true;

    const auto decision =
        ScreenSwitchArbiter::decide(rightHandComputer(), ScreenEdge::Left, dragging);

    CHECK(decision.kind == SwitchDecision::Kind::Stay);
}

TEST_CASE("a held mouse button does not block moving between desktops") {
    // Dragging a window from one desktop to the next is a normal thing to do,
    // and the drag survives it because the computer never changes.
    ScreenSwitchArbiter::Conditions dragging;
    dragging.mouseButtonHeld = true;

    const auto outwards =
        ScreenSwitchArbiter::decide(rightHandComputer(3, 1), ScreenEdge::Right, dragging);
    const auto inwards =
        ScreenSwitchArbiter::decide(rightHandComputer(3, 3), ScreenEdge::Left, dragging);

    CHECK(outwards.kind == SwitchDecision::Kind::ChangeVirtualDesktop);
    CHECK(inwards.kind == SwitchDecision::Kind::ChangeVirtualDesktop);
}

TEST_CASE("the switch lock stops every kind of movement") {
    ScreenSwitchArbiter::Conditions locked;
    locked.switchingLocked = true;

    CHECK(ScreenSwitchArbiter::decide(rightHandComputer(), ScreenEdge::Left, locked).kind ==
          SwitchDecision::Kind::Stay);
    CHECK(ScreenSwitchArbiter::decide(rightHandComputer(3, 1), ScreenEdge::Right, locked).kind ==
          SwitchDecision::Kind::Stay);
}

TEST_CASE("gaming mode stops every kind of movement") {
    // The pointer is passed through as relative movement and must never leave
    // the current computer, or aiming in a game throws the cursor elsewhere.
    ScreenSwitchArbiter::Conditions gaming;
    gaming.gamingMode = true;

    CHECK(ScreenSwitchArbiter::decide(rightHandComputer(), ScreenEdge::Left, gaming).kind ==
          SwitchDecision::Kind::Stay);
    CHECK(ScreenSwitchArbiter::decide(rightHandComputer(3, 2), ScreenEdge::Left, gaming).kind ==
          SwitchDecision::Kind::Stay);
}

TEST_CASE("an edge press that is not left or right does nothing") {
    CHECK(ScreenSwitchArbiter::decide(rightHandComputer(), ScreenEdge::None, kNothingBlocking).kind ==
          SwitchDecision::Kind::Stay);
    CHECK(ScreenSwitchArbiter::decide(rightHandComputer(), ScreenEdge::Middle, kNothingBlocking)
              .kind == SwitchDecision::Kind::Stay);
}

TEST_CASE("screens of the same height need no height mapping") {
    const ScreenBorder identical{0, kMaximumScreenCoordinate};

    CHECK(mapHeightBetweenScreens(12345, identical, identical) == 12345);
}

TEST_CASE("moving to a shorter screen compresses the height into its band") {
    // The taller screen spans the whole grid; the shorter one occupies the
    // middle of it. A height halfway down the tall screen lands halfway down
    // the short one's band.
    const ScreenBorder tall{0, kMaximumScreenCoordinate};
    const ScreenBorder shortScreen{8000, 24000};

    const auto middle = mapHeightBetweenScreens(kMaximumScreenCoordinate / 2, tall, shortScreen);

    CHECK(middle == doctest::Approx(16000).epsilon(0.01));
    CHECK(mapHeightBetweenScreens(0, tall, shortScreen) == 8000);
}

TEST_CASE("moving to a taller screen expands the band across the grid") {
    const ScreenBorder shortScreen{8000, 24000};
    const ScreenBorder tall{0, kMaximumScreenCoordinate};

    CHECK(mapHeightBetweenScreens(8000, shortScreen, tall) == kMinimumScreenCoordinate);
    CHECK(mapHeightBetweenScreens(24000, shortScreen, tall) == kMaximumScreenCoordinate);
    CHECK(mapHeightBetweenScreens(16000, shortScreen, tall) ==
          doctest::Approx(kMaximumScreenCoordinate / 2).epsilon(0.02));
}

TEST_CASE("a height outside the calibrated band clamps rather than extrapolating") {
    // Extrapolating would place the pointer somewhere the user was not
    // pointing, possibly off the target screen entirely.
    const ScreenBorder shortScreen{8000, 24000};
    const ScreenBorder tall{0, kMaximumScreenCoordinate};

    CHECK(mapHeightBetweenScreens(100, shortScreen, tall) == kMinimumScreenCoordinate);
    CHECK(mapHeightBetweenScreens(32000, shortScreen, tall) == kMaximumScreenCoordinate);
}

TEST_CASE("mapping always lands inside the grid") {
    const ScreenBorder odd{5000, 9000};
    const ScreenBorder wide{0, kMaximumScreenCoordinate};

    for (const auto height : {0, 1, 4999, 7000, 9001, 20000, kMaximumScreenCoordinate}) {
        const auto mapped = mapHeightBetweenScreens(height, odd, wide);
        CHECK(mapped >= kMinimumScreenCoordinate);
        CHECK(mapped <= kMaximumScreenCoordinate);
    }
}

TEST_CASE("an uncalibrated screen is handled without dividing by zero") {
    const ScreenBorder degenerate{5000, 5000};
    const ScreenBorder normal{0, kMaximumScreenCoordinate};

    CHECK(mapHeightBetweenScreens(1234, degenerate, normal) == 1234);
}

TEST_CASE("the layout answers where the pointer stands relative to the border") {
    const ScreenLayout atBorder = rightHandComputer(3, 1);
    const ScreenLayout inTheMiddle = rightHandComputer(3, 2);
    const ScreenLayout furthestOut = rightHandComputer(3, 3);

    CHECK(atBorder.isOnBorderScreen());
    CHECK(atBorder.hasScreenFurtherOut());

    CHECK_FALSE(inTheMiddle.isOnBorderScreen());
    CHECK(inTheMiddle.hasScreenFurtherOut());

    CHECK_FALSE(furthestOut.isOnBorderScreen());
    CHECK_FALSE(furthestOut.hasScreenFurtherOut());
}

}  // TEST_SUITE("switching.arbiter")
