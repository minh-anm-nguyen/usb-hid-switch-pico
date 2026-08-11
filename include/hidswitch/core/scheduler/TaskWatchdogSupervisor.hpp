#pragma once

#include "hidswitch/util/Time.hpp"

#include <atomic>
#include <cstdint>

namespace hidswitch::core::scheduler {

/// Decides whether the hardware watchdog should keep being fed.
///
/// The firmware runs two loops on two cores. One drives the USB device side and
/// the computer attached to it; the other drives the USB host side, the serial
/// link and the status light. If the second one stops — wedged in a driver, or
/// spinning on something that never completes — the first carries on happily,
/// and the device looks alive while doing half its job. A keyboard that has
/// stopped responding is worse than one that visibly reboots.
///
/// So the second loop records that it is still going round, and the first
/// refuses to feed the watchdog when that record goes stale. The watchdog then
/// resets the whole device, which takes a moment and restores it to working
/// order.
///
/// The same mechanism is used deliberately: asking for a reboot simply stops
/// the feeding, and the watchdog does the rest. There is no separate reset
/// path to get wrong.
class TaskWatchdogSupervisor {
public:
    /// How long the supervised loop may go unheard from before the device is
    /// considered wedged. Must be comfortably under the hardware watchdog's own
    /// timeout, so that the decision is made here rather than by running out of
    /// time.
    explicit TaskWatchdogSupervisor(util::Microseconds allowedSilence) noexcept
        : allowedSilence_(allowedSilence) {}

    /// Called by the supervised loop on every pass.
    ///
    /// Stored as a truncated thirty-two bit count. The two cores share this
    /// value, and a thirty-two bit aligned store is indivisible on this
    /// hardware while a sixty-four bit one is not — a half-updated timestamp
    /// read by the other core could look like an hour into the future. The
    /// truncation wraps about every seventy-one minutes, which the comparison
    /// below is written to survive.
    void recordActivity(util::Microseconds now) noexcept {
        lastActivity_.store(static_cast<std::uint32_t>(now.value()), std::memory_order_relaxed);
    }

    /// True when the watchdog should be fed at `now`.
    [[nodiscard]] bool shouldFeedWatchdog(util::Microseconds now) const noexcept {
        if (rebootRequested_.load(std::memory_order_relaxed)) {
            return false;
        }

        const auto current = static_cast<std::uint32_t>(now.value());
        const std::uint32_t last = lastActivity_.load(std::memory_order_relaxed);

        // Unsigned subtraction, so a wrap of the truncated counter gives the
        // right elapsed time rather than an enormous one.
        const std::uint32_t elapsed = current - last;

        return elapsed < static_cast<std::uint32_t>(allowedSilence_.value());
    }

    /// Asks for the device to restart, by letting the watchdog expire.
    ///
    /// Used after storing new firmware and after leaving configuration mode.
    /// Routing it through the watchdog rather than through a reset instruction
    /// means there is only one way the device ever restarts, and it is the one
    /// that gets exercised constantly.
    void requestReboot() noexcept { rebootRequested_.store(true, std::memory_order_relaxed); }

    [[nodiscard]] bool isRebootRequested() const noexcept {
        return rebootRequested_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] util::Microseconds allowedSilence() const noexcept { return allowedSilence_; }

private:
    util::Microseconds allowedSilence_;

    /// Written by the supervised loop, read by the supervising one.
    std::atomic<std::uint32_t> lastActivity_{0};

    std::atomic<bool> rebootRequested_{false};
};

}  // namespace hidswitch::core::scheduler
