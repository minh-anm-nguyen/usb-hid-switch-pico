// Covers where the pointer is and how far a mouse movement takes it.
//
// Both halves are felt directly by the user rather than observed in a log, so
// the tests are written around what should be true in the hand: slow movement
// stays precise, a flick crosses the screen, a diagonal drag stays straight,
// and the pointer never escapes the grid or wraps around it.

#include <doctest.h>

#include "hidswitch/core/input/MouseMovementScaler.hpp"
#include "hidswitch/core/input/PointerPositionTracker.hpp"
#include "hidswitch/core/input/ScreenGeometry.hpp"

#include <cstdint>

namespace {

using namespace hidswitch::core::input;

constexpr MouseMovementScaler::Settings kDefaultSettings{16, 28, true};
constexpr MouseMovementScaler::Settings kWithoutAcceleration{16, 28, false};

}  // namespace

TEST_SUITE("input.pointer") {

TEST_CASE("a fresh tracker sits at the origin") {
    const PointerPositionTracker tracker;

    CHECK(tracker.position() == ScreenPosition{0, 0});
}

TEST_CASE("moving adds the offset to the position") {
    PointerPositionTracker tracker;
    tracker.setPosition({1000, 2000});

    const auto outcome = tracker.moveBy(150, -400);

    CHECK(outcome.position == ScreenPosition{1150, 1600});
    CHECK(tracker.position() == ScreenPosition{1150, 1600});
    CHECK(outcome.edgePressed == ScreenEdge::None);
}

TEST_CASE("movement saturates at the edges instead of wrapping") {
    // An accelerated flick overshoots the grid routinely, and a pointer that
    // reappeared on the opposite side would be unusable.
    PointerPositionTracker tracker;

    SUBCASE("pushed left") {
        tracker.setPosition({100, 100});
        tracker.moveBy(-50000, -50000);
        CHECK(tracker.position() == ScreenPosition{0, 0});
    }

    SUBCASE("pushed right") {
        tracker.setPosition({100, 100});
        tracker.moveBy(50000, 50000);
        CHECK(tracker.position() ==
              ScreenPosition{kMaximumScreenCoordinate, kMaximumScreenCoordinate});
    }
}

TEST_CASE("reaching an edge is reported") {
    PointerPositionTracker tracker;

    SUBCASE("the left edge") {
        tracker.setPosition({10, 5000});
        CHECK(tracker.moveBy(-50, 0).edgePressed == ScreenEdge::Left);
    }

    SUBCASE("the right edge") {
        tracker.setPosition({kMaximumScreenCoordinate - 10, 5000});
        CHECK(tracker.moveBy(50, 0).edgePressed == ScreenEdge::Right);
    }

    SUBCASE("stopping exactly on the edge does not count as pressing it") {
        tracker.setPosition({10, 5000});
        CHECK(tracker.moveBy(-10, 0).edgePressed == ScreenEdge::None);
        CHECK(tracker.position().x == 0);
    }
}

TEST_CASE("a threshold makes the user push deliberately") {
    // Without it the pointer slips onto the other computer while aiming for
    // something near the edge of this one.
    PointerPositionTracker tracker;
    tracker.setPosition({0, 5000});

    CHECK(tracker.moveBy(-200, 0, 500).edgePressed == ScreenEdge::None);
    CHECK(tracker.moveBy(-600, 0, 500).edgePressed == ScreenEdge::Left);
}

TEST_CASE("a stationary pointer on the edge does not keep pressing it") {
    // A zero movement cannot press against anything, however close to the edge
    // the pointer already sits — otherwise resting there would switch computers
    // over and over.
    PointerPositionTracker tracker;
    tracker.setPosition({0, 5000});

    CHECK(tracker.moveBy(0, 0).edgePressed == ScreenEdge::None);
    CHECK(tracker.moveBy(0, 300).edgePressed == ScreenEdge::None);
}

TEST_CASE("vertical movement never reports an edge") {
    // Only the left and right edges hand control to another computer; the top
    // and bottom simply stop the pointer.
    PointerPositionTracker tracker;
    tracker.setPosition({5000, 0});

    CHECK(tracker.moveBy(0, -5000).edgePressed == ScreenEdge::None);
    CHECK(tracker.position().y == 0);
}

TEST_CASE("the pointer can be placed on a named edge") {
    // What happens when control arrives from the other computer: the pointer
    // enters on the side it was pushed towards, so movement looks continuous
    // across the two screens.
    PointerPositionTracker tracker;
    tracker.setPosition({5000, 12345});

    SUBCASE("left") {
        tracker.placeOnEdge(ScreenEdge::Left);
        CHECK(tracker.position() == ScreenPosition{0, 12345});
    }

    SUBCASE("right") {
        tracker.placeOnEdge(ScreenEdge::Right);
        CHECK(tracker.position() == ScreenPosition{kMaximumScreenCoordinate, 12345});
    }

    SUBCASE("nowhere in particular leaves it alone") {
        tracker.placeOnEdge(ScreenEdge::None);
        CHECK(tracker.position() == ScreenPosition{5000, 12345});
    }
}

TEST_CASE("setting a position out of range clamps it") {
    PointerPositionTracker tracker;

    tracker.setPosition({-500, 99999});

    CHECK(tracker.position() == ScreenPosition{0, kMaximumScreenCoordinate});
}

TEST_CASE("a stationary mouse is not accelerated") {
    CHECK(MouseMovementScaler::accelerationFactorFor(0, 0) == MouseMovementScaler::kUnitFactor);
}

TEST_CASE("slow movement is left alone so it stays precise") {
    // The curve is flat below its first point. Scaling slow movement down
    // towards zero would make fine positioning impossible.
    CHECK(MouseMovementScaler::accelerationFactorFor(1, 0) == MouseMovementScaler::kUnitFactor);
    CHECK(MouseMovementScaler::accelerationFactorFor(2, 0) == MouseMovementScaler::kUnitFactor);
}

TEST_CASE("fast movement is accelerated up to the curve's limit") {
    // Flat above the last point too, so a flick does not accelerate without
    // bound.
    const std::int32_t atLimit = MouseMovementScaler::accelerationFactorFor(70, 0);
    const std::int32_t wellPast = MouseMovementScaler::accelerationFactorFor(5000, 0);

    CHECK(atLimit == 4 * MouseMovementScaler::kUnitFactor);
    CHECK(wellPast == atLimit);
}

TEST_CASE("the acceleration factor rises with the size of the movement") {
    std::int32_t previous = 0;

    for (const std::int32_t magnitude : {1, 3, 8, 20, 35, 50, 65, 80}) {
        const std::int32_t factor = MouseMovementScaler::accelerationFactorFor(magnitude, 0);
        CHECK(factor >= previous);
        previous = factor;
    }
}

TEST_CASE("the factor between two curve points is interpolated") {
    // Halfway between magnitude 5 (factor 1.10) and magnitude 15 (factor 1.40)
    // should land near 1.25.
    const std::int32_t factor = MouseMovementScaler::accelerationFactorFor(10, 0);

    CHECK(factor > 282);
    CHECK(factor < 358);
    CHECK(factor == doctest::Approx(320).epsilon(0.02));
}

TEST_CASE("acceleration depends on the whole movement, not one axis at a time") {
    // Accelerating each axis separately makes a diagonal drag curve away from
    // the straight line the hand made, because the smaller component gets the
    // smaller factor. A movement of 30 by 40 has a magnitude of 50.
    const std::int32_t diagonal = MouseMovementScaler::accelerationFactorFor(30, 40);
    const std::int32_t straight = MouseMovementScaler::accelerationFactorFor(50, 0);

    CHECK(diagonal == straight);
}

TEST_CASE("a diagonal drag keeps its direction") {
    // The practical consequence of the above: the ratio between the axes is
    // preserved through scaling.
    const MouseMovementScaler::Settings square{16, 16, true};
    const auto scaled = MouseMovementScaler::scale(30, 40, square, false);

    CHECK(scaled.x * 4 == doctest::Approx(scaled.y * 3).epsilon(0.01));
}

TEST_CASE("negative movement is scaled symmetrically") {
    const auto rightward = MouseMovementScaler::scale(20, 0, kDefaultSettings, false);
    const auto leftward = MouseMovementScaler::scale(-20, 0, kDefaultSettings, false);

    CHECK(leftward.x == -rightward.x);
}

TEST_CASE("the speed setting scales movement directly") {
    const MouseMovementScaler::Settings slow{8, 8, false};
    const MouseMovementScaler::Settings fast{16, 16, false};

    const auto slowMovement = MouseMovementScaler::scale(10, 10, slow, false);
    const auto fastMovement = MouseMovementScaler::scale(10, 10, fast, false);

    CHECK(slowMovement.x == 80);
    CHECK(fastMovement.x == 160);
}

TEST_CASE("horizontal and vertical speeds are independent") {
    // Two monitors rarely have the same shape, so the pointer needs a different
    // speed per axis to feel the same in both directions.
    const auto scaled = MouseMovementScaler::scale(10, 10, kWithoutAcceleration, false);

    CHECK(scaled.x == 160);
    CHECK(scaled.y == 280);
}

TEST_CASE("precision mode slows the pointer to a quarter") {
    const auto normal = MouseMovementScaler::scale(10, 10, kWithoutAcceleration, false);
    const auto precise = MouseMovementScaler::scale(10, 10, kWithoutAcceleration, true);

    CHECK(precise.x == normal.x / 4);
    CHECK(precise.y == normal.y / 4);
}

TEST_CASE("acceleration can be turned off entirely") {
    const auto accelerated = MouseMovementScaler::scale(50, 0, kDefaultSettings, false);
    const auto linear = MouseMovementScaler::scale(50, 0, kWithoutAcceleration, false);

    CHECK(accelerated.x > linear.x);
    CHECK(linear.x == 50 * 16);
}

TEST_CASE("a large movement does not overflow") {
    // Sixteen-bit deltas are within what a high-resolution mouse can report,
    // and the squared magnitude of two of them approaches the limit of an
    // unsigned word.
    const auto scaled = MouseMovementScaler::scale(32767, 32767, kDefaultSettings, false);

    CHECK(scaled.x > 0);
    CHECK(scaled.y > 0);
}

TEST_CASE("scaling and clamping together keep the pointer on the grid") {
    PointerPositionTracker tracker;
    tracker.setPosition({16000, 16000});

    // A flick of four hundred counts, accelerated fourfold and multiplied by
    // the speed setting, asks to travel far beyond the remaining half screen.
    const auto scaled = MouseMovementScaler::scale(400, 400, kDefaultSettings, false);
    REQUIRE(scaled.x > kMaximumScreenCoordinate / 2);

    const auto outcome = tracker.moveBy(scaled.x, scaled.y);

    CHECK(outcome.position.x == kMaximumScreenCoordinate);
    CHECK(outcome.position.y == kMaximumScreenCoordinate);
    CHECK(outcome.edgePressed == ScreenEdge::Right);
}

}  // TEST_SUITE("input.pointer")
