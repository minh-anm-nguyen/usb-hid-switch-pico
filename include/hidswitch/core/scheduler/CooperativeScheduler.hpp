#pragma once

#include "hidswitch/core/scheduler/ScheduledTask.hpp"
#include "hidswitch/util/StaticVector.hpp"
#include "hidswitch/util/Time.hpp"

#include <cstddef>
#include <optional>
#include <string_view>

namespace hidswitch::core::scheduler {

/// Runs a fixed set of tasks in a loop, each at its own interval.
///
/// There is no operating system on this device and no need for one. What the
/// firmware does is a handful of short jobs at known rates: service the USB
/// stack as fast as possible, drain the keyboard queue two thousand times a
/// second, blink a light thirty times a second, send a heartbeat once. A loop
/// that checks each in turn and runs whichever is due does that in a few dozen
/// instructions, with no stacks to size, no context to switch, and no way for
/// two tasks to be inside the same data at once.
///
/// The clock is passed in rather than read here. That makes every pass work
/// from one consistent instant — a task that takes a while does not make the
/// tasks behind it think time has moved on — and it means the scheduler can be
/// tested by handing it whatever times the test likes.
template <std::size_t Capacity>
class CooperativeScheduler {
public:
    static constexpr std::size_t kCapacity = Capacity;

    constexpr CooperativeScheduler() noexcept = default;

    /// Adds a task. Returns false when the scheduler is full, which is a
    /// compile-time-known condition the composition root should never hit.
    bool add(const ScheduledTask& task) noexcept {
        if (!task.isBound()) {
            return false;
        }

        return tasks_.pushBack(task);
    }

    /// Adds a task bound to a method, which is how the composition root builds
    /// its task sets.
    template <auto Method, typename Receiver>
    bool add(std::string_view name, util::Microseconds period, Receiver& receiver) noexcept {
        return add(ScheduledTask::bind<Method>(name, period, receiver));
    }

    /// Runs every task that is due at `now`, in the order they were added.
    ///
    /// Order is the only priority mechanism there is: a task added earlier runs
    /// earlier within a pass. The USB tasks go first for that reason.
    std::size_t runDueTasks(util::Microseconds now) noexcept {
        std::size_t ran = 0;

        for (ScheduledTask& task : tasks_) {
            if (task.runIfDue(now)) {
                ++ran;
            }
        }

        return ran;
    }

    [[nodiscard]] std::size_t size() const noexcept { return tasks_.size(); }

    [[nodiscard]] bool isEmpty() const noexcept { return tasks_.empty(); }

    /// The task named `name`, for diagnostics and tests.
    [[nodiscard]] const ScheduledTask* find(std::string_view name) const noexcept {
        for (const ScheduledTask& task : tasks_) {
            if (task.name() == name) {
                return &task;
            }
        }

        return nullptr;
    }

    [[nodiscard]] const ScheduledTask& at(std::size_t index) const noexcept { return tasks_[index]; }

private:
    util::StaticVector<ScheduledTask, Capacity> tasks_;
};

}  // namespace hidswitch::core::scheduler
