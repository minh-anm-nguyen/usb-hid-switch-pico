#pragma once

#include "hidswitch/core/input/MouseReport.hpp"
#include "hidswitch/core/input/ScreenGeometry.hpp"
#include "hidswitch/util/Time.hpp"

#include <cstdint>
#include <string_view>

namespace hidswitch::core::screensaver {

/// One way of moving the pointer on a computer that is being left idle.
///
/// The purpose is to keep a session from locking, or a screensaver from
/// starting, on the computer nobody is using — which the operating system
/// decides purely on whether input has arrived. Any movement will do, so what
/// differs between patterns is how visible and how frequent it is.
///
/// A pattern carries the state of its own animation, so it is stateful and each
/// call returns the next step.
class IScreensaverPattern {
public:
    IScreensaverPattern() = default;
    IScreensaverPattern(const IScreensaverPattern&) = delete;
    IScreensaverPattern& operator=(const IScreensaverPattern&) = delete;

    virtual ~IScreensaverPattern() = default;

    /// How long to wait between movements.
    [[nodiscard]] virtual util::Microseconds interval() const noexcept = 0;

    /// The next step of the animation.
    [[nodiscard]] virtual input::MouseReport nextMovement() noexcept = 0;

    /// Returns the animation to its starting state, so that each idle period
    /// begins the same way rather than resuming wherever the last one stopped.
    virtual void reset() noexcept = 0;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

protected:
    IScreensaverPattern(IScreensaverPattern&&) = default;
    IScreensaverPattern& operator=(IScreensaverPattern&&) = default;
};

/// The pointer travels across the screen and bounces off the edges.
///
/// Unmistakably deliberate, which is the point: someone glancing at the screen
/// can see the machine is being kept awake on purpose rather than behaving
/// oddly. It needs a fast update rate to look like motion rather than like a
/// pointer teleporting around.
class BouncingPointerPattern final : public IScreensaverPattern {
public:
    /// How far the pointer travels per step, per axis. The two differ so the
    /// path does not settle into a diagonal that retraces itself.
    static constexpr input::ScreenCoordinate kHorizontalStep = 20;
    static constexpr input::ScreenCoordinate kVerticalStep = 25;

    [[nodiscard]] util::Microseconds interval() const noexcept override {
        return util::milliseconds(5);
    }

    [[nodiscard]] input::MouseReport nextMovement() noexcept override;

    void reset() noexcept override;

    [[nodiscard]] std::string_view name() const noexcept override { return "bouncing"; }

private:
    input::ScreenPosition position_;
    input::ScreenCoordinate horizontalStep_ = kHorizontalStep;
    input::ScreenCoordinate verticalStep_ = kVerticalStep;
};

/// The pointer twitches by a pixel or two every few seconds.
///
/// Barely noticeable, and enough to register as activity. Reported as relative
/// movement so that it disturbs nothing: the pointer returns to where it was on
/// the next step, and no absolute position is claimed that might fight with
/// whatever the user does when they come back.
class TwitchingPointerPattern final : public IScreensaverPattern {
public:
    /// How far the pointer twitches. Small enough not to disturb anything the
    /// pointer is resting on.
    static constexpr std::int16_t kTwitchDistance = 2;

    [[nodiscard]] util::Microseconds interval() const noexcept override {
        return util::seconds(10);
    }

    [[nodiscard]] input::MouseReport nextMovement() noexcept override;

    void reset() noexcept override;

    [[nodiscard]] std::string_view name() const noexcept override { return "twitching"; }

private:
    /// Alternated on every step, so the pointer returns to where it started.
    bool movingDown_ = true;
};

}  // namespace hidswitch::core::screensaver
