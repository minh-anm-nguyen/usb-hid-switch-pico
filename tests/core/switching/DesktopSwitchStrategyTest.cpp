// Covers moving between one computer's own virtual desktops.
//
// There is no common mechanism across systems, which is the whole reason this
// is a strategy: Linux needs nothing, Windows needs the pointer switched to
// relative movement, macOS needs to be nudged across the boundary. Each of
// those was worked out against the real system, so the tests pin down what each
// plan contains rather than re-deriving why.

#include <doctest.h>

#include "hidswitch/core/input/MouseReport.hpp"
#include "hidswitch/core/input/ScreenGeometry.hpp"
#include "hidswitch/core/switching/DesktopSwitchStrategy.hpp"
#include "hidswitch/core/switching/ScreenLayout.hpp"

#include <cstdint>

namespace {

using namespace hidswitch::core::switching;
using hidswitch::core::input::kMaximumScreenCoordinate;
using hidswitch::core::input::kMinimumScreenCoordinate;
using hidswitch::core::input::MouseReport;
using hidswitch::core::input::PointerMode;
using hidswitch::core::input::ScreenEdge;
using hidswitch::core::input::ScreenPosition;

constexpr std::uint8_t kNoButtons = 0;
constexpr std::uint8_t kLeftButtonHeld = 0x01;

}  // namespace

TEST_SUITE("switching.desktop-strategy") {

TEST_CASE("a pointer entering a desktop arrives on the opposite edge") {
    // Pushing right means entering the next desktop from its left, which is
    // what makes the movement look continuous.
    const ContinuousDesktopSwitchStrategy strategy;

    CHECK(strategy.planSwitch(ScreenEdge::Right, 2, kNoButtons).entryEdge == ScreenEdge::Left);
    CHECK(strategy.planSwitch(ScreenEdge::Left, 1, kNoButtons).entryEdge == ScreenEdge::Right);
}

TEST_CASE("a continuous desktop needs nothing sent") {
    // The window manager has already joined the desktops into one coordinate
    // space, so an absolute position moves between them by itself.
    const ContinuousDesktopSwitchStrategy strategy;
    const DesktopSwitchPlan plan = strategy.planSwitch(ScreenEdge::Right, 2, kNoButtons);

    CHECK(plan.reports.empty());
    CHECK_FALSE(plan.useRelativePointer);
    CHECK(strategy.name() == "continuous");
}

TEST_CASE("Windows needs relative movement beyond the first desktop") {
    // A position always refers to the desktop currently in view, so stating one
    // would drag the pointer straight back.
    const WindowsDesktopSwitchStrategy strategy;

    CHECK(strategy.planSwitch(ScreenEdge::Right, 2, kNoButtons).useRelativePointer);
    CHECK(strategy.planSwitch(ScreenEdge::Right, 3, kNoButtons).useRelativePointer);
}

TEST_CASE("Windows returns to absolute positioning on the first desktop") {
    const WindowsDesktopSwitchStrategy strategy;

    CHECK_FALSE(strategy.planSwitch(ScreenEdge::Left, 1, kNoButtons).useRelativePointer);
}

TEST_CASE("Windows sends nothing of its own") {
    const WindowsDesktopSwitchStrategy strategy;

    CHECK(strategy.planSwitch(ScreenEdge::Right, 2, kNoButtons).reports.empty());
}

TEST_CASE("macOS is placed at the edge and then nudged across") {
    // It will not follow an absolute pointer across a desktop boundary, so the
    // sequence is: place at the edge, then push with relative movement.
    const MacOsDesktopSwitchStrategy strategy;
    const DesktopSwitchPlan plan = strategy.planSwitch(ScreenEdge::Right, 2, kNoButtons);

    REQUIRE(plan.reports.size() == 1 + MacOsDesktopSwitchStrategy::kNudgeCount);

    const MouseReport& placement = plan.reports[0];
    CHECK(placement.mode() == PointerMode::Absolute);
    CHECK(placement.horizontal() == kMaximumScreenCoordinate);

    for (std::size_t index = 1; index < plan.reports.size(); ++index) {
        CHECK(plan.reports[index].mode() == PointerMode::Relative);
        CHECK(plan.reports[index].horizontal() == MacOsDesktopSwitchStrategy::kNudgeDistance);
    }
}

TEST_CASE("the macOS placement sits at the vertical middle of the edge") {
    // The middle, so that desktops of different heights all have something at
    // the crossing point.
    const MacOsDesktopSwitchStrategy strategy;
    const DesktopSwitchPlan plan = strategy.planSwitch(ScreenEdge::Left, 1, kNoButtons);

    CHECK(plan.reports[0].horizontal() == kMinimumScreenCoordinate);
    CHECK(plan.reports[0].vertical() == kMaximumScreenCoordinate / 2);
}

TEST_CASE("the macOS nudges point the way the pointer was travelling") {
    const MacOsDesktopSwitchStrategy strategy;
    const DesktopSwitchPlan leftwards = strategy.planSwitch(ScreenEdge::Left, 1, kNoButtons);

    CHECK(leftwards.reports[1].horizontal() == -MacOsDesktopSwitchStrategy::kNudgeDistance);
    CHECK(leftwards.entryEdge == ScreenEdge::Right);
}

TEST_CASE("a drag in progress survives the macOS placement") {
    const MacOsDesktopSwitchStrategy strategy;
    const DesktopSwitchPlan plan = strategy.planSwitch(ScreenEdge::Right, 2, kLeftButtonHeld);

    CHECK(plan.reports[0].buttons() == kLeftButtonHeld);
}

TEST_CASE("the macOS nudges carry no buttons even mid-drag") {
    // A button repeated on the relative interface would be left pressed there
    // when the absolute interface releases it, and the pointer would stay stuck
    // down afterwards.
    const MacOsDesktopSwitchStrategy strategy;
    const DesktopSwitchPlan plan = strategy.planSwitch(ScreenEdge::Right, 2, kLeftButtonHeld);

    for (std::size_t index = 1; index < plan.reports.size(); ++index) {
        CHECK(plan.reports[index].buttons() == 0);
    }
}

TEST_CASE("a direction that is not left or right plans nothing") {
    const MacOsDesktopSwitchStrategy strategy;
    const DesktopSwitchPlan plan = strategy.planSwitch(ScreenEdge::None, 2, kNoButtons);

    CHECK(plan.reports.empty());
    CHECK(plan.entryEdge == ScreenEdge::None);
}

TEST_CASE("each operating system selects its own strategy") {
    const DesktopSwitchStrategySelector selector;

    CHECK(selector.forOperatingSystem(OperatingSystem::MacOs).name() == "macos");
    CHECK(selector.forOperatingSystem(OperatingSystem::Windows).name() == "windows");
    CHECK(selector.forOperatingSystem(OperatingSystem::Linux).name() == "continuous");
    CHECK(selector.forOperatingSystem(OperatingSystem::Android).name() == "continuous");
}

TEST_CASE("an unrecognised system gets the strategy that cannot make things worse") {
    const DesktopSwitchStrategySelector selector;

    CHECK(selector.forOperatingSystem(OperatingSystem::Other).name() == "continuous");
    CHECK(selector.forOperatingSystem(static_cast<OperatingSystem>(200)).name() == "continuous");
}

TEST_CASE("an absolute report states a position and a relative one a movement") {
    const MouseReport placed = MouseReport::atPosition(ScreenPosition{1234, 5678}, 0x03);
    const MouseReport moved = MouseReport::ofMovement(-7, 9);

    CHECK(placed.mode() == PointerMode::Absolute);
    CHECK(placed.horizontal() == 1234);
    CHECK(placed.vertical() == 5678);
    CHECK(placed.buttons() == 0x03);

    CHECK(moved.mode() == PointerMode::Relative);
    CHECK(moved.horizontal() == -7);
    CHECK(moved.vertical() == 9);
}

TEST_CASE("a mouse report round-trips through its wire format") {
    MouseReport original = MouseReport::atPosition(ScreenPosition{32000, 100}, 0x05);
    original.setWheel(-3);
    original.setPan(2);

    const MouseReport recovered = MouseReport::fromWireBytes(original.wireBytes());

    CHECK(recovered == original);
    CHECK(recovered.wheel() == -3);
    CHECK(recovered.pan() == 2);
    CHECK(original.wireBytes().size() == MouseReport::kWireSize);
}

TEST_CASE("a short payload becomes an empty report") {
    const std::array<std::byte, 3> truncated{std::byte{1}, std::byte{2}, std::byte{3}};

    const MouseReport recovered =
        MouseReport::fromWireBytes(hidswitch::util::Span<const std::byte>(truncated));

    CHECK(recovered.horizontal() == 0);
    CHECK(recovered.buttons() == 0);
}

TEST_CASE("a relative report with nothing in it is idle") {
    // Absolute reports always say something, since they state where the pointer
    // is; only an empty relative report can be dropped.
    CHECK(MouseReport::ofMovement(0, 0).isIdle());
    CHECK_FALSE(MouseReport::ofMovement(1, 0).isIdle());
    CHECK_FALSE(MouseReport::atPosition(ScreenPosition{0, 0}).isIdle());
}

}  // TEST_SUITE("switching.desktop-strategy")
