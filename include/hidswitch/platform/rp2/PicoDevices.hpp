#pragma once

#include "hidswitch/hal/BoardRole.hpp"
#include "hidswitch/hal/IStatusLight.hpp"
#include "hidswitch/hal/ISystemClock.hpp"
#include "hidswitch/hal/ISystemControl.hpp"
#include "hidswitch/util/Time.hpp"

#include <cstdint>

namespace hidswitch::platform::rp2 {

/// Disables interrupts for as long as it exists.
///
/// Flash on this part is read through a cache that is bypassed while the flash
/// itself is being written, so any code that runs during a write must already
/// be in RAM — including interrupt handlers, which are not. The window has to
/// be closed, and closing it by hand at every exit from a function is exactly
/// the bookkeeping that rots when the function grows a new early return.
class InterruptGuard {
public:
    InterruptGuard() noexcept;

    InterruptGuard(const InterruptGuard&) = delete;
    InterruptGuard& operator=(const InterruptGuard&) = delete;
    InterruptGuard(InterruptGuard&&) = delete;
    InterruptGuard& operator=(InterruptGuard&&) = delete;

    ~InterruptGuard();

private:
    std::uint32_t savedState_;
};

/// The part's own microsecond timer.
class PicoSystemClock final : public hal::ISystemClock {
public:
    [[nodiscard]] util::Microseconds now() const noexcept override;
};

/// The light soldered to the board.
class PicoStatusLight final : public hal::IStatusLight {
public:
    /// Claims the pin and drives it low.
    PicoStatusLight() noexcept;

    void setLit(bool isLit) noexcept override;

    [[nodiscard]] bool isLit() const noexcept override;
};

/// The part's hardware watchdog.
class PicoWatchdogTimer final : public hal::IWatchdogTimer {
public:
    void start(util::Microseconds timeout) noexcept override;

    void feed() noexcept override;
};

/// Restarting, and the registers that survive a restart.
class PicoSystemController final : public hal::ISystemController {
public:
    void restart() noexcept override;

    void restartIntoBootloader() noexcept override;

    void leaveRestartNote(std::uint32_t note) noexcept override;

    [[nodiscard]] std::uint32_t takeRestartNote() noexcept override;
};

/// Works out which of the two boards this is, by probing the serial receive pin.
///
/// The trick is that only one board's receive line is driven — by the isolator
/// between the two — while the other's is left floating. So the pin is pulled
/// high and low in a set sequence and read back each time. A floating pin
/// follows whatever it is pulled to and matches the sequence exactly; a driven
/// one does not, and the first mismatch settles the question.
///
/// A sequence rather than a single test, because a floating pin can read either
/// way by chance. Eight alternating values make a false answer vanishingly
/// unlikely, and the whole thing costs a few dozen milliseconds once at
/// start-up.
class PicoBoardRoleDetector final : public hal::IBoardRoleDetector {
public:
    [[nodiscard]] hal::BoardRole detectRole() override;
};

/// Brings the part up: system clock, and anything else that must happen before
/// the peripherals are touched.
///
/// Separated from the objects above because it runs once, in a fixed order,
/// before any of them exist.
void configureSystemClock() noexcept;

}  // namespace hidswitch::platform::rp2
