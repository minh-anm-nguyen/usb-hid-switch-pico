// Covers the check that notices when half the firmware has stopped.
//
// One core drives the computer attached to it; the other drives the USB host
// side, the serial link and the status light. If the second stops, the first
// carries on and the device looks alive while doing half its job. These tests
// pin down when that is detected and what happens next.

#include <doctest.h>

#include "hidswitch/core/scheduler/TaskWatchdogSupervisor.hpp"
#include "hidswitch/util/Time.hpp"

#include <cstdint>
#include <limits>

namespace {

using hidswitch::core::scheduler::TaskWatchdogSupervisor;
using hidswitch::util::microseconds;
using hidswitch::util::milliseconds;

}  // namespace

TEST_SUITE("scheduler.watchdog") {

TEST_CASE("a loop that keeps reporting in keeps the device alive") {
    TaskWatchdogSupervisor supervisor{milliseconds(500)};

    for (std::uint64_t elapsed = 0; elapsed < 5'000'000; elapsed += 1000) {
        supervisor.recordActivity(microseconds(elapsed));
        CHECK(supervisor.shouldFeedWatchdog(microseconds(elapsed)));
    }
}

TEST_CASE("a loop that goes silent stops the watchdog being fed") {
    // The device then resets, which takes a moment and restores it to working
    // order. A keyboard that has stopped responding is worse than one that
    // visibly reboots.
    TaskWatchdogSupervisor supervisor{milliseconds(500)};

    supervisor.recordActivity(microseconds(1'000'000));

    CHECK(supervisor.shouldFeedWatchdog(microseconds(1'400'000)));
    CHECK_FALSE(supervisor.shouldFeedWatchdog(microseconds(1'500'000)));
    CHECK_FALSE(supervisor.shouldFeedWatchdog(microseconds(2'000'000)));
}

TEST_CASE("reporting in again revives it") {
    TaskWatchdogSupervisor supervisor{milliseconds(500)};

    supervisor.recordActivity(microseconds(0));
    REQUIRE_FALSE(supervisor.shouldFeedWatchdog(microseconds(600'000)));

    supervisor.recordActivity(microseconds(600'000));

    CHECK(supervisor.shouldFeedWatchdog(microseconds(600'001)));
}

TEST_CASE("the check survives the wrap of the truncated counter") {
    // The shared timestamp is thirty-two bits, which wraps about every
    // seventy-one minutes. A device left running overnight crosses that
    // boundary many times.
    TaskWatchdogSupervisor supervisor{milliseconds(500)};

    constexpr std::uint64_t justBeforeWrap = std::numeric_limits<std::uint32_t>::max() - 1000;

    supervisor.recordActivity(microseconds(justBeforeWrap));

    CHECK(supervisor.shouldFeedWatchdog(microseconds(justBeforeWrap + 500)));
    CHECK(supervisor.shouldFeedWatchdog(microseconds(justBeforeWrap + 1500)));
    CHECK_FALSE(supervisor.shouldFeedWatchdog(microseconds(justBeforeWrap + 600'000)));
}

TEST_CASE("asking for a reboot stops the feeding") {
    // Routing every restart through the watchdog means there is only one way
    // the device ever restarts, and it is the one exercised constantly.
    TaskWatchdogSupervisor supervisor{milliseconds(500)};
    supervisor.recordActivity(microseconds(0));

    REQUIRE(supervisor.shouldFeedWatchdog(microseconds(1)));

    supervisor.requestReboot();

    CHECK(supervisor.isRebootRequested());
    CHECK_FALSE(supervisor.shouldFeedWatchdog(microseconds(2)));
}

TEST_CASE("a reboot request is not undone by further activity") {
    TaskWatchdogSupervisor supervisor{milliseconds(500)};

    supervisor.requestReboot();
    supervisor.recordActivity(microseconds(1000));

    CHECK_FALSE(supervisor.shouldFeedWatchdog(microseconds(1000)));
}

TEST_CASE("a supervisor that has heard nothing at all still allows a start") {
    // At start-up both the recorded time and the current time are near zero, so
    // the device is not reset before its second core has had a chance to run.
    const TaskWatchdogSupervisor supervisor{milliseconds(500)};

    CHECK(supervisor.shouldFeedWatchdog(microseconds(0)));
    CHECK(supervisor.allowedSilence() == milliseconds(500));
}

}  // TEST_SUITE("scheduler.watchdog")
