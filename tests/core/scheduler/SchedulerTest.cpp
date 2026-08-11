// Covers the loop that runs everything, and the check that notices when half of
// it has stopped.
//
// Because the clock is a parameter rather than something read internally, a
// test can run a simulated hour through the scheduler in a fraction of a second
// and check exactly which tasks ran when.

#include <doctest.h>

#include "hidswitch/core/scheduler/CooperativeScheduler.hpp"
#include "hidswitch/core/scheduler/ScheduledTask.hpp"
#include "hidswitch/core/scheduler/TaskWatchdogSupervisor.hpp"
#include "hidswitch/util/Time.hpp"

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace {

using namespace hidswitch::core::scheduler;
using hidswitch::util::intervalFromHertz;
using hidswitch::util::kRunEveryPass;
using hidswitch::util::microseconds;
using hidswitch::util::Microseconds;
using hidswitch::util::milliseconds;

/// Stands in for the objects the composition root schedules methods on.
class WorkRecorder {
public:
    void serviceUsb() { ++usbRuns; }

    void drainKeyboardQueue() { ++keyboardRuns; }

    void blinkLight() {
        ++lightRuns;
        order.push_back("light");
    }

    void sendHeartbeat() {
        ++heartbeatRuns;
        order.push_back("heartbeat");
    }

    int usbRuns = 0;
    int keyboardRuns = 0;
    int lightRuns = 0;
    int heartbeatRuns = 0;
    std::vector<std::string> order;
};

}  // namespace

TEST_SUITE("scheduler.cooperative") {

TEST_CASE("a task with no interval runs on every pass") {
    // What the USB tasks need: not periodic work, but a stack to be serviced as
    // often as the core can manage.
    WorkRecorder recorder;
    CooperativeScheduler<4> scheduler;

    REQUIRE(scheduler.add<&WorkRecorder::serviceUsb>("usb", kRunEveryPass, recorder));

    for (std::uint64_t tick = 0; tick < 5; ++tick) {
        scheduler.runDueTasks(microseconds(tick));
    }

    CHECK(recorder.usbRuns == 5);
}

TEST_CASE("a periodic task runs at its interval and not before") {
    WorkRecorder recorder;
    CooperativeScheduler<4> scheduler;

    scheduler.add<&WorkRecorder::blinkLight>("light", milliseconds(10), recorder);

    // Runs once immediately, since it has never run.
    scheduler.runDueTasks(microseconds(0));
    CHECK(recorder.lightRuns == 1);

    scheduler.runDueTasks(microseconds(9'999));
    CHECK(recorder.lightRuns == 1);

    scheduler.runDueTasks(microseconds(10'000));
    CHECK(recorder.lightRuns == 2);
}

TEST_CASE("a task runs about as often as its rate asks") {
    WorkRecorder recorder;
    CooperativeScheduler<4> scheduler;

    scheduler.add<&WorkRecorder::sendHeartbeat>("heartbeat", intervalFromHertz(100), recorder);

    // One simulated second, sampled every hundred microseconds.
    for (std::uint64_t elapsed = 0; elapsed < 1'000'000; elapsed += 100) {
        scheduler.runDueTasks(microseconds(elapsed));
    }

    CHECK(recorder.heartbeatRuns == doctest::Approx(100).epsilon(0.02));
}

TEST_CASE("a late pass does not turn into a burst of catch-up runs") {
    // Measuring the next run from now rather than from when it was due is what
    // prevents that. On a device with no slack, a burst would make the next
    // pass late as well, and the problem would feed itself.
    WorkRecorder recorder;
    CooperativeScheduler<4> scheduler;

    scheduler.add<&WorkRecorder::blinkLight>("light", milliseconds(1), recorder);
    scheduler.runDueTasks(microseconds(0));
    REQUIRE(recorder.lightRuns == 1);

    // Nothing ran for a whole second.
    scheduler.runDueTasks(microseconds(1'000'000));

    CHECK(recorder.lightRuns == 2);
}

TEST_CASE("tasks run in the order they were added") {
    // Order is the only priority mechanism there is, which is why the USB tasks
    // are added first.
    WorkRecorder recorder;
    CooperativeScheduler<4> scheduler;

    scheduler.add<&WorkRecorder::blinkLight>("light", kRunEveryPass, recorder);
    scheduler.add<&WorkRecorder::sendHeartbeat>("heartbeat", kRunEveryPass, recorder);

    scheduler.runDueTasks(microseconds(0));

    REQUIRE(recorder.order.size() == 2);
    CHECK(recorder.order[0] == "light");
    CHECK(recorder.order[1] == "heartbeat");
}

TEST_CASE("every pass works from one consistent instant") {
    // A task that takes a while must not make the tasks behind it think time
    // has moved on, or their intervals would drift apart from each other.
    WorkRecorder recorder;
    CooperativeScheduler<4> scheduler;

    scheduler.add<&WorkRecorder::blinkLight>("light", milliseconds(10), recorder);
    scheduler.add<&WorkRecorder::sendHeartbeat>("heartbeat", milliseconds(10), recorder);

    scheduler.runDueTasks(microseconds(0));
    scheduler.runDueTasks(microseconds(10'000));

    CHECK(recorder.lightRuns == 2);
    CHECK(recorder.heartbeatRuns == 2);
    CHECK(scheduler.find("light")->nextRun() == scheduler.find("heartbeat")->nextRun());
}

TEST_CASE("the number of tasks that ran is reported") {
    WorkRecorder recorder;
    CooperativeScheduler<4> scheduler;

    scheduler.add<&WorkRecorder::serviceUsb>("usb", kRunEveryPass, recorder);
    scheduler.add<&WorkRecorder::blinkLight>("light", milliseconds(10), recorder);

    CHECK(scheduler.runDueTasks(microseconds(0)) == 2);
    CHECK(scheduler.runDueTasks(microseconds(1)) == 1);
}

TEST_CASE("a full scheduler refuses more tasks rather than overflowing") {
    WorkRecorder recorder;
    CooperativeScheduler<2> scheduler;

    CHECK(scheduler.add<&WorkRecorder::serviceUsb>("one", kRunEveryPass, recorder));
    CHECK(scheduler.add<&WorkRecorder::blinkLight>("two", kRunEveryPass, recorder));
    CHECK_FALSE(scheduler.add<&WorkRecorder::sendHeartbeat>("three", kRunEveryPass, recorder));

    CHECK(scheduler.size() == 2);
}

TEST_CASE("an unbound task is refused") {
    CooperativeScheduler<2> scheduler;

    CHECK_FALSE(scheduler.add(ScheduledTask{}));
    CHECK(scheduler.isEmpty());
}

TEST_CASE("tasks can be found by name and count their runs") {
    WorkRecorder recorder;
    CooperativeScheduler<4> scheduler;

    scheduler.add<&WorkRecorder::drainKeyboardQueue>("keyboard-queue", intervalFromHertz(2000),
                                                     recorder);

    scheduler.runDueTasks(microseconds(0));
    scheduler.runDueTasks(microseconds(500));

    const ScheduledTask* task = scheduler.find("keyboard-queue");
    REQUIRE(task != nullptr);
    CHECK(task->runCount() == 2);
    CHECK(task->period() == microseconds(500));
    CHECK(scheduler.find("nothing-called-this") == nullptr);
}

}  // TEST_SUITE("scheduler.cooperative")
