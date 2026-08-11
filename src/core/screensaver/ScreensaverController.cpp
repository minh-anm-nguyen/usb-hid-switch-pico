#include "hidswitch/core/screensaver/ScreensaverController.hpp"

namespace hidswitch::core::screensaver {

using config::ScreensaverMode;
using config::ScreensaverSettings;
using input::MouseReport;
using util::Microseconds;

IScreensaverPattern* ScreensaverController::patternFor(ScreensaverMode mode) noexcept {
    switch (mode) {
        case ScreensaverMode::Bouncing:
            return &bouncing_;

        case ScreensaverMode::Twitching:
            return &twitching_;

        case ScreensaverMode::Disabled:
            break;
    }

    // Includes any stored mode this build does not recognise, which can happen
    // after a downgrade. Doing nothing is the safe reading.
    return nullptr;
}

void ScreensaverController::stop() noexcept {
    bouncing_.reset();
    twitching_.reset();
    hasMoved_ = false;
    isRunning_ = false;
}

std::optional<MouseReport> ScreensaverController::update(const ScreensaverSettings& settings,
                                                         Microseconds now,
                                                         Microseconds lastActivity,
                                                         const Conditions& conditions) noexcept {
    IScreensaverPattern* pattern = patternFor(static_cast<ScreensaverMode>(settings.mode));

    if (pattern == nullptr) {
        stop();
        return std::nullopt;
    }

    if (settings.onlyWhenInactive != 0 && conditions.computerIsSelected) {
        stop();
        return std::nullopt;
    }

    // now can precede lastActivity only if the caller passes inconsistent
    // times; treating that as no idle time at all is the harmless reading.
    const Microseconds idleFor = now < lastActivity ? Microseconds{} : now - lastActivity;
    const auto idleThreshold = Microseconds(settings.idleBeforeStartMicroseconds);

    if (idleFor < idleThreshold) {
        stop();
        return std::nullopt;
    }

    // A runtime limit means the pointer is kept moving for a while and then
    // left alone, so the machine can lock once the user has genuinely gone
    // away. Zero means it never stops.
    if (settings.maximumRuntimeMicroseconds != 0) {
        const Microseconds stopAfter =
            idleThreshold + Microseconds(settings.maximumRuntimeMicroseconds);

        if (idleFor > stopAfter) {
            stop();
            return std::nullopt;
        }
    }

    // Sending to a host that is unplugged or asleep achieves nothing, and may
    // wake it — precisely the opposite of leaving it alone.
    if (!conditions.computerIsListening) {
        isRunning_ = false;
        return std::nullopt;
    }

    if (hasMoved_ && (now - lastMovement_) < pattern->interval()) {
        return std::nullopt;
    }

    lastMovement_ = now;
    hasMoved_ = true;
    isRunning_ = true;

    return pattern->nextMovement();
}

}  // namespace hidswitch::core::screensaver
