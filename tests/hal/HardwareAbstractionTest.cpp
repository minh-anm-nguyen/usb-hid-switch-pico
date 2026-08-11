// Covers the hardware abstraction layer: the do-nothing implementations, and
// the small amount of behaviour the interfaces provide themselves.
//
// The layer is mostly declarations, so there is not much here to test. What
// there is matters, though — the do-nothing implementations stand in for
// devices that are genuinely absent during normal operation, not only during
// tests.

#include <doctest.h>

#include "fakes/FakeHardware.hpp"

#include "hidswitch/hal/BoardRole.hpp"
#include "hidswitch/hal/NullDevices.hpp"
#include "hidswitch/util/Time.hpp"

#include <cstdint>

namespace {

using namespace hidswitch::hal;
using hidswitch::util::microseconds;
using hidswitch::util::milliseconds;

}  // namespace

TEST_SUITE("hal.abstraction") {

TEST_CASE("the two board roles are each other's opposite") {
    CHECK(otherRole(BoardRole::First) == BoardRole::Second);
    CHECK(otherRole(BoardRole::Second) == BoardRole::First);
    CHECK(otherRole(otherRole(BoardRole::First)) == BoardRole::First);
}

TEST_CASE("a role indexes the per-board arrays") {
    CHECK(toIndex(BoardRole::First) == 0);
    CHECK(toIndex(BoardRole::Second) == 1);
    CHECK(describe(BoardRole::Second) == "second");
}

TEST_CASE("toggling a light reports its new state") {
    // Provided by the interface itself, so that every implementation gets it
    // right rather than each having to.
    hidswitch::testing::FakeStatusLight light;

    CHECK(light.toggle());
    CHECK(light.isLit());
    CHECK_FALSE(light.toggle());
    CHECK_FALSE(light.isLit());
    CHECK(light.changeCount == 2);
}

TEST_CASE("setting a light to what it already is changes nothing") {
    hidswitch::testing::FakeStatusLight light;

    light.setLit(true);
    light.setLit(true);

    CHECK(light.changeCount == 1);
}

TEST_CASE("a light that is not there still behaves like one") {
    // Null objects exist so that callers do not have to check for a missing
    // device on every use. One forgotten check is a crash.
    NullStatusLight light;

    CHECK_FALSE(light.isLit());
    CHECK(light.toggle());
    CHECK(light.isLit());
}

TEST_CASE("keyboard lights that are not there report that nothing was set") {
    // The ordinary state of the board with the mouse attached, not an error.
    NullKeyboardIndicators indicators;

    CHECK_FALSE(indicators.setIndicators(0x07));
}

TEST_CASE("a cable that is not connected accepts sends and receives nothing") {
    NullSerialLink link;

    const std::array<std::byte, 3> frame{std::byte{1}, std::byte{2}, std::byte{3}};

    CHECK(link.transmit(hidswitch::util::Span<const std::byte>(frame)));
    CHECK_FALSE(link.isTransmitting());
    CHECK(link.receiveBuffer().empty());
    CHECK(link.receiveWritePosition() == 0);
}

TEST_CASE("a computer that is not plugged in refuses every report") {
    // Refusing rather than pretending to accept is what keeps reports queued
    // until a computer is actually there to take them.
    NullComputerInterface computer;

    CHECK_FALSE(computer.isConnected());
    CHECK_FALSE(computer.sendKeyboardReport(hidswitch::core::input::KeyboardReport{}));
    CHECK_FALSE(computer.sendMouseReport(hidswitch::core::input::MouseReport{}));
    CHECK_FALSE(computer.sendConsumerControl(0x00E9));
    CHECK_FALSE(computer.sendSystemControl(0x82));
    CHECK_FALSE(computer.sendVendorReport(hidswitch::util::Span<const std::byte>()));
}

TEST_CASE("a refused report is not recorded as having been sent") {
    hidswitch::testing::FakeComputerInterface computer;
    computer.acceptsReports = false;

    CHECK_FALSE(computer.sendKeyboardReport(hidswitch::core::input::KeyboardReport{}));
    CHECK(computer.keyboardReports.empty());

    computer.acceptsReports = true;

    CHECK(computer.sendKeyboardReport(hidswitch::core::input::KeyboardReport{}));
    CHECK(computer.keyboardReports.size() == 1);
}

TEST_CASE("a busy cable refuses a send rather than dropping it") {
    hidswitch::testing::FakeSerialLink link;
    const std::array<std::byte, 2> frame{std::byte{0xAA}, std::byte{0x55}};

    link.isBusy = true;
    CHECK_FALSE(link.transmit(hidswitch::util::Span<const std::byte>(frame)));
    CHECK(link.transmitted.empty());

    link.isBusy = false;
    CHECK(link.transmit(hidswitch::util::Span<const std::byte>(frame)));
    CHECK(link.transmitted.size() == 1);
}

TEST_CASE("a restart note survives being taken exactly once") {
    // A note read twice would put the device back into configuration mode on
    // every subsequent restart.
    hidswitch::testing::FakeSystemController controller;

    controller.leaveRestartNote(0xC0FFEE);

    CHECK(controller.takeRestartNote() == 0xC0FFEE);
    CHECK(controller.takeRestartNote() == 0);
}

TEST_CASE("a restart is recorded rather than performed") {
    // The interface deliberately does not promise never to return, so that a
    // test can check a restart was asked for at the right moment.
    hidswitch::testing::FakeSystemController controller;

    controller.restart();
    controller.restartIntoBootloader();

    CHECK(controller.restartCount == 1);
    CHECK(controller.bootloaderRestartCount == 1);
}

TEST_CASE("a watchdog remembers how it was started") {
    hidswitch::testing::FakeWatchdogTimer watchdog;

    watchdog.start(milliseconds(500));
    watchdog.feed();
    watchdog.feed();

    CHECK(watchdog.isStarted);
    CHECK(watchdog.configuredTimeout == milliseconds(500));
    CHECK(watchdog.feedCount == 2);
}

TEST_CASE("a clock moves only when the test moves it") {
    hidswitch::testing::FakeSystemClock clock;

    CHECK(clock.now() == microseconds(0));

    clock.advanceBy(milliseconds(250));

    CHECK(clock.now() == milliseconds(250));
}

TEST_CASE("a board reports the role it was told to have") {
    hidswitch::testing::FakeBoardRoleDetector detector{BoardRole::Second};

    CHECK(detector.detectRole() == BoardRole::Second);
    CHECK(detector.detectCount == 1);
}

}  // TEST_SUITE("hal.abstraction")
