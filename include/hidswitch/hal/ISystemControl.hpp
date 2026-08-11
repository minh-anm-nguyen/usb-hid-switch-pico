#pragma once

#include "hidswitch/util/Time.hpp"

namespace hidswitch::hal {

/// The hardware watchdog.
///
/// Set going at start-up and fed on every pass of the main loop while the
/// firmware is healthy. If feeding stops — because the second core has wedged,
/// or because a restart was asked for — the device resets. This is the only way
/// the device ever restarts, so it is also the only restart path that can be
/// wrong, and it is exercised constantly.
class IWatchdogTimer {
public:
    IWatchdogTimer() = default;
    IWatchdogTimer(const IWatchdogTimer&) = delete;
    IWatchdogTimer& operator=(const IWatchdogTimer&) = delete;

    virtual ~IWatchdogTimer() = default;

    /// Starts the watchdog with the given timeout. Once started it cannot be
    /// stopped, only fed.
    virtual void start(util::Microseconds timeout) noexcept = 0;

    virtual void feed() noexcept = 0;

protected:
    IWatchdogTimer(IWatchdogTimer&&) = default;
    IWatchdogTimer& operator=(IWatchdogTimer&&) = default;
};

/// Restarting the device, and the store that survives a restart.
class ISystemController {
public:
    ISystemController() = default;
    ISystemController(const ISystemController&) = delete;
    ISystemController& operator=(const ISystemController&) = delete;

    virtual ~ISystemController() = default;

    /// Restarts immediately.
    ///
    /// Not marked as never returning, although on real hardware it does not.
    /// Promising that in the interface would make the abstraction impossible to
    /// stand in for, and a test that had to genuinely never return could not
    /// check that a restart was asked for at the right moment.
    virtual void restart() noexcept = 0;

    /// Restarts into the chip's own bootloader, where the device appears as a
    /// disk drive and firmware can be written by copying a file onto it. The
    /// escape hatch when everything else has gone wrong.
    virtual void restartIntoBootloader() noexcept = 0;

    /// Leaves a note for the firmware that starts after the next restart.
    ///
    /// Needed because configuration mode changes what the device presents over
    /// USB, which can only be decided before the USB stack starts — so the
    /// decision has to be made, then the device restarted, then the note read.
    /// The registers this uses keep their contents across a reset, which
    /// ordinary memory does not.
    virtual void leaveRestartNote(std::uint32_t note) noexcept = 0;

    /// Reads and clears the note. Returns zero when there was none, so that a
    /// note is acted on exactly once and a second restart returns to normal.
    [[nodiscard]] virtual std::uint32_t takeRestartNote() noexcept = 0;

protected:
    ISystemController(ISystemController&&) = default;
    ISystemController& operator=(ISystemController&&) = default;
};

}  // namespace hidswitch::hal
