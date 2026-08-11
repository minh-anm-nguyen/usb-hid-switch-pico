// Covers keeping an idle computer awake.
//
// Every decision here is about elapsed time, and every input is a parameter, so
// these tests run days of simulated idleness in a few microseconds and check
// exactly where each boundary falls.

#include <doctest.h>

#include "hidswitch/core/config/DeviceConfiguration.hpp"
#include "hidswitch/core/input/MouseReport.hpp"
#include "hidswitch/core/input/ScreenGeometry.hpp"
#include "hidswitch/core/screensaver/ScreensaverController.hpp"
#include "hidswitch/core/screensaver/ScreensaverPattern.hpp"

#include <cstdint>

namespace {

using namespace hidswitch::core::screensaver;
using hidswitch::core::config::ScreensaverMode;
using hidswitch::core::config::ScreensaverSettings;
using hidswitch::core::input::kMaximumScreenCoordinate;
using hidswitch::core::input::kMinimumScreenCoordinate;
using hidswitch::core::input::MouseReport;
using hidswitch::core::input::PointerMode;
using hidswitch::util::microseconds;
using hidswitch::util::Microseconds;
using hidswitch::util::milliseconds;
using hidswitch::util::seconds;

/// Settings that start moving the pointer after four minutes and never stop.
ScreensaverSettings settingsFor(ScreensaverMode mode, std::uint64_t idleSeconds = 240,
                                std::uint64_t maximumSeconds = 0) {
    ScreensaverSettings settings;
    settings.mode = static_cast<std::uint8_t>(mode);
    settings.idleBeforeStartMicroseconds = idleSeconds * 1'000'000;
    settings.maximumRuntimeMicroseconds = maximumSeconds * 1'000'000;
    return settings;
}

constexpr ScreensaverController::Conditions kIdleAndListening{false, true};

}  // namespace

TEST_SUITE("screensaver.controller") {

TEST_CASE("nothing happens while the screensaver is turned off") {
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Disabled);

    CHECK_FALSE(controller.update(settings, seconds(10'000), microseconds(0), kIdleAndListening)
                    .has_value());
    CHECK_FALSE(controller.isRunning());
}

TEST_CASE("nothing happens before the computer has been idle long enough") {
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 240);

    CHECK_FALSE(
        controller.update(settings, seconds(239), microseconds(0), kIdleAndListening).has_value());
}

TEST_CASE("the pointer starts moving once the idle time has passed") {
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 240);

    const auto movement =
        controller.update(settings, seconds(240), microseconds(0), kIdleAndListening);

    REQUIRE(movement.has_value());
    CHECK(controller.isRunning());
}

TEST_CASE("movements are spaced by the pattern's own interval") {
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 240);

    REQUIRE(controller.update(settings, seconds(240), microseconds(0), kIdleAndListening)
                .has_value());

    // The bouncing pattern updates every five milliseconds, so that it looks
    // like motion rather than like a pointer teleporting around.
    CHECK_FALSE(controller
                    .update(settings, seconds(240) + milliseconds(4), microseconds(0),
                            kIdleAndListening)
                    .has_value());
    CHECK(controller
              .update(settings, seconds(240) + milliseconds(5), microseconds(0), kIdleAndListening)
              .has_value());
}

TEST_CASE("real input stops the pointer moving") {
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 240);

    REQUIRE(controller.update(settings, seconds(300), microseconds(0), kIdleAndListening)
                .has_value());

    // Someone touched the keyboard a moment ago.
    CHECK_FALSE(controller.update(settings, seconds(301), seconds(300), kIdleAndListening)
                    .has_value());
    CHECK_FALSE(controller.isRunning());
}

TEST_CASE("a runtime limit lets the machine lock once the user has gone") {
    // The point of the limit: keep the session alive while someone is still at
    // their desk using the other computer, but let it lock if they leave.
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 240, 600);

    CHECK(controller.update(settings, seconds(250), microseconds(0), kIdleAndListening)
              .has_value());
    CHECK(controller.update(settings, seconds(800), microseconds(0), kIdleAndListening)
              .has_value());

    // Four minutes of idling plus ten minutes of running is the whole allowance.
    CHECK_FALSE(controller.update(settings, seconds(900), microseconds(0), kIdleAndListening)
                    .has_value());
}

TEST_CASE("no runtime limit means the pointer keeps moving indefinitely") {
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 240, 0);

    CHECK(controller.update(settings, seconds(100'000), microseconds(0), kIdleAndListening)
              .has_value());
}

TEST_CASE("the pointer is left alone on the computer being used") {
    ScreensaverController controller;
    auto settings = settingsFor(ScreensaverMode::Bouncing, 240);
    settings.onlyWhenInactive = 1;

    ScreensaverController::Conditions inUse;
    inUse.computerIsSelected = true;
    inUse.computerIsListening = true;

    CHECK_FALSE(controller.update(settings, seconds(300), microseconds(0), inUse).has_value());
    CHECK(controller.update(settings, seconds(300), microseconds(0), kIdleAndListening)
              .has_value());
}

TEST_CASE("without that setting the pointer moves on either computer") {
    ScreensaverController controller;
    auto settings = settingsFor(ScreensaverMode::Bouncing, 240);
    settings.onlyWhenInactive = 0;

    ScreensaverController::Conditions inUse;
    inUse.computerIsSelected = true;
    inUse.computerIsListening = true;

    CHECK(controller.update(settings, seconds(300), microseconds(0), inUse).has_value());
}

TEST_CASE("nothing is sent to a computer that is not listening") {
    // Sending to a suspended host achieves nothing and may wake it, which is
    // precisely the opposite of leaving it alone.
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 240);

    ScreensaverController::Conditions asleep;
    asleep.computerIsListening = false;

    CHECK_FALSE(controller.update(settings, seconds(300), microseconds(0), asleep).has_value());
    CHECK_FALSE(controller.isRunning());
}

TEST_CASE("an unrecognised mode does nothing") {
    // Possible after a downgrade, where the stored settings name a mode this
    // build does not have.
    ScreensaverController controller;
    ScreensaverSettings settings;
    settings.mode = 99;

    CHECK_FALSE(controller.update(settings, seconds(1000), microseconds(0), kIdleAndListening)
                    .has_value());
}

TEST_CASE("inconsistent times are treated as no idle time at all") {
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 240);

    CHECK_FALSE(
        controller.update(settings, seconds(10), seconds(1000), kIdleAndListening).has_value());
}

TEST_CASE("the bouncing pattern reports absolute positions and stays on screen") {
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 0);

    for (std::uint64_t step = 0; step < 20'000; ++step) {
        const auto movement =
            controller.update(settings, milliseconds(step * 5), microseconds(0), kIdleAndListening);

        REQUIRE(movement.has_value());
        CHECK(movement->mode() == PointerMode::Absolute);
        CHECK(movement->horizontal() >= kMinimumScreenCoordinate);
        CHECK(movement->horizontal() <= kMaximumScreenCoordinate);
        CHECK(movement->vertical() >= kMinimumScreenCoordinate);
        CHECK(movement->vertical() <= kMaximumScreenCoordinate);
    }
}

TEST_CASE("the bouncing pattern actually moves") {
    BouncingPointerPattern pattern;

    const MouseReport first = pattern.nextMovement();
    const MouseReport second = pattern.nextMovement();

    CHECK(first != second);
    CHECK(second.horizontal() > first.horizontal());
    CHECK(pattern.name() == "bouncing");
}

TEST_CASE("the bouncing pattern reverses at an edge instead of stopping there") {
    BouncingPointerPattern pattern;

    hidswitch::core::input::ScreenCoordinate previous = 0;
    bool sawReversal = false;

    for (int step = 0; step < 4000; ++step) {
        const hidswitch::core::input::ScreenCoordinate current = pattern.nextMovement().horizontal();

        if (step > 0 && current < previous) {
            sawReversal = true;
            break;
        }

        previous = current;
    }

    CHECK(sawReversal);
}

TEST_CASE("the twitching pattern nudges relatively and returns") {
    // Relative, so it disturbs nothing: the pointer comes back to where it was
    // and no absolute position is claimed that might fight with the user.
    TwitchingPointerPattern pattern;

    const MouseReport down = pattern.nextMovement();
    const MouseReport up = pattern.nextMovement();

    CHECK(down.mode() == PointerMode::Relative);
    CHECK(down.vertical() == TwitchingPointerPattern::kTwitchDistance);
    CHECK(up.vertical() == -TwitchingPointerPattern::kTwitchDistance);
    CHECK(down.horizontal() == 0);
    CHECK(pattern.name() == "twitching");
}

TEST_CASE("the twitching pattern is far less frequent than the bouncing one") {
    const BouncingPointerPattern bouncing;
    const TwitchingPointerPattern twitching;

    CHECK(bouncing.interval() == milliseconds(5));
    CHECK(twitching.interval() == seconds(10));
}

TEST_CASE("each idle period starts the animation afresh") {
    ScreensaverController controller;
    const auto settings = settingsFor(ScreensaverMode::Bouncing, 240);

    const auto firstOfFirstRun =
        controller.update(settings, seconds(300), microseconds(0), kIdleAndListening);
    REQUIRE(firstOfFirstRun.has_value());

    CHECK(controller.update(settings, seconds(305), microseconds(0), kIdleAndListening).has_value());
    CHECK(controller.update(settings, seconds(310), microseconds(0), kIdleAndListening).has_value());

    // The user came back, then left again.
    controller.stop();

    const auto firstOfSecondRun =
        controller.update(settings, seconds(900), seconds(600), kIdleAndListening);

    REQUIRE(firstOfSecondRun.has_value());
    CHECK(*firstOfSecondRun == *firstOfFirstRun);
}

}  // TEST_SUITE("screensaver.controller")
