#pragma once

#include "hidswitch/core/config/DeviceConfiguration.hpp"
#include "hidswitch/core/input/MouseReport.hpp"
#include "hidswitch/core/screensaver/ScreensaverPattern.hpp"
#include "hidswitch/util/Time.hpp"

#include <optional>

namespace hidswitch::core::screensaver {

/// Decides when to move the pointer on an idle computer, and how.
///
/// Every decision comes down to elapsed time, and every input needed to make it
/// is a parameter: the settings, the current time, when this computer last saw
/// input, and whether it is the one being used. Nothing is read from a clock or
/// a global here, which is what lets the tests below run days of simulated idle
/// time in a few microseconds.
///
/// The conditions are checked in a deliberate order, from the ones that mean
/// "never" to the ones that mean "not yet":
///
///   1. Turned off, or set to a mode this build does not have.
///   2. This computer is the one being used, and the user asked for the
///      pointer to be left alone in that case.
///   3. Not idle long enough yet.
///   4. Idle so long that the run has been going for its full allowance — at
///      which point the computer is allowed to lock after all, because the user
///      has genuinely gone away.
///   5. The computer is not listening: unplugged, or asleep.
///   6. Not yet time for the next step of the animation.
class ScreensaverController {
public:
    /// State the controller cannot work out for itself.
    struct Conditions {
        /// True when this board's computer is the one currently receiving
        /// input. Most setups only want the pointer moved on the other one.
        bool computerIsSelected = false;

        /// True when the computer is connected and awake. Sending to a
        /// suspended host achieves nothing and may wake it, which is precisely
        /// the opposite of leaving it alone.
        bool computerIsListening = true;
    };

    ScreensaverController() = default;

    /// Returns the movement to send now, or nothing.
    ///
    /// `lastActivity` is when this computer last saw real input, from which the
    /// idle time follows.
    [[nodiscard]] std::optional<input::MouseReport> update(
        const config::ScreensaverSettings& settings, util::Microseconds now,
        util::Microseconds lastActivity, const Conditions& conditions) noexcept;

    /// True when the controller produced a movement on its most recent update.
    [[nodiscard]] bool isRunning() const noexcept { return isRunning_; }

    /// Abandons any animation in progress, so the next idle period starts
    /// afresh rather than resuming mid-bounce.
    void stop() noexcept;

private:
    /// The pattern for a mode, or nullptr when the mode is off or unknown.
    [[nodiscard]] IScreensaverPattern* patternFor(config::ScreensaverMode mode) noexcept;

    BouncingPointerPattern bouncing_;
    TwitchingPointerPattern twitching_;

    util::Microseconds lastMovement_;
    bool hasMoved_ = false;
    bool isRunning_ = false;
};

}  // namespace hidswitch::core::screensaver
