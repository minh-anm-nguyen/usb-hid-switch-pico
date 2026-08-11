#pragma once

#include "hidswitch/util/Time.hpp"

#include <string_view>

namespace hidswitch::core::scheduler {

/// A piece of work the scheduler runs at intervals.
///
/// A task is a method bound to the object that owns the state it works on,
/// stored as a plain function pointer and a receiver pointer. Nothing is
/// allocated, and the indirect call is one load and one branch — which matters,
/// because the fastest of these runs two thousand times a second alongside a
/// USB stack.
///
/// Tasks are cooperative: each one runs to completion before the next is
/// considered. There is no preemption and nothing to synchronise, but a task
/// that blocks stops everything behind it, so each is written to do a little
/// work and return.
class ScheduledTask {
public:
    using RunFunction = void (*)(void* receiver);

    constexpr ScheduledTask() noexcept = default;

    /// Binds a method to run every `period`.
    ///
    /// A period of zero means "on every pass", which is what the USB tasks
    /// need: they are not periodic work but a stack that must be serviced as
    /// often as the core can manage.
    template <auto Method, typename Receiver>
    [[nodiscard]] static ScheduledTask bind(std::string_view name, util::Microseconds period,
                                            Receiver& receiver) noexcept {
        return ScheduledTask{name, period, &invokeMethod<Method, Receiver>, &receiver};
    }

    /// Runs the task if it is due, and schedules the next run.
    ///
    /// The next run is measured from now rather than from when it was due. A
    /// task that was delayed — because the pass before it took longer than
    /// usual — does not then try to catch up by running repeatedly, which on a
    /// device with no slack would turn one late pass into a burst that makes
    /// the next one late as well.
    bool runIfDue(util::Microseconds now) noexcept {
        if (run_ == nullptr || now < nextRun_) {
            return false;
        }

        nextRun_ = now + period_;
        run_(receiver_);
        ++runCount_;

        return true;
    }

    [[nodiscard]] constexpr std::string_view name() const noexcept { return name_; }

    [[nodiscard]] constexpr util::Microseconds period() const noexcept { return period_; }

    [[nodiscard]] constexpr util::Microseconds nextRun() const noexcept { return nextRun_; }

    [[nodiscard]] constexpr bool isBound() const noexcept { return run_ != nullptr; }

    /// How many times the task has run, for diagnostics.
    [[nodiscard]] constexpr std::uint32_t runCount() const noexcept { return runCount_; }

private:
    constexpr ScheduledTask(std::string_view name, util::Microseconds period, RunFunction run,
                            void* receiver) noexcept
        : name_(name), period_(period), run_(run), receiver_(receiver) {}

    template <auto Method, typename Receiver>
    static void invokeMethod(void* receiver) {
        (static_cast<Receiver*>(receiver)->*Method)();
    }

    std::string_view name_;
    util::Microseconds period_;
    util::Microseconds nextRun_;
    RunFunction run_ = nullptr;
    void* receiver_ = nullptr;
    std::uint32_t runCount_ = 0;
};

}  // namespace hidswitch::core::scheduler
