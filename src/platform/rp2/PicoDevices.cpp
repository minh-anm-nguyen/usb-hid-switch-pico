#include "hidswitch/platform/rp2/PicoDevices.hpp"

#include "hidswitch/platform/BoardTraits.hpp"
#include "hidswitch/platform/rp2/Pinout.hpp"

#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <hardware/sync.h>
#include <hardware/watchdog.h>
#include <pico/bootrom.h>
#include <pico/stdlib.h>
#include <pico/time.h>

#include <array>

namespace hidswitch::platform::rp2 {

namespace {

/// Scratch registers that survive a reset. The chip provides several; these two
/// are used together so that a stale value in one cannot be mistaken for a
/// deliberate note.
constexpr unsigned kNoteRegister = 5;
constexpr unsigned kNoteGuardRegister = 6;

/// Written alongside a note. Both must match for the note to be believed, which
/// rules out an uninitialised register that happens to hold the right value.
constexpr std::uint32_t kNoteGuardValue = 0x5748'4353;

/// How long the pin under test is given to settle before being read. Long
/// enough for the pull resistor to charge whatever is hanging off it.
constexpr std::uint32_t kProbeSettleMilliseconds = 3;

/// The values the probe pulls the pin to, in order. Alternating rather than
/// uniform, so that a pin stuck at one level fails the sequence immediately.
constexpr std::array<bool, 8> kProbeSequence{true, false, false, true, true, false, true, false};

}  // namespace

InterruptGuard::InterruptGuard() noexcept : savedState_(save_and_disable_interrupts()) {}

InterruptGuard::~InterruptGuard() {
    restore_interrupts(savedState_);
}

util::Microseconds PicoSystemClock::now() const noexcept {
    return util::Microseconds(time_us_64());
}

PicoStatusLight::PicoStatusLight() noexcept {
    gpio_init(pins::kStatusLight);
    gpio_set_dir(pins::kStatusLight, GPIO_OUT);
    gpio_put(pins::kStatusLight, false);
}

void PicoStatusLight::setLit(bool isLit) noexcept {
    gpio_put(pins::kStatusLight, isLit);
}

bool PicoStatusLight::isLit() const noexcept {
    return gpio_get_out_level(pins::kStatusLight);
}

void PicoWatchdogTimer::start(util::Microseconds timeout) noexcept {
    // Paused while a debugger has the core stopped, so that stepping through
    // code does not reset the device out from under the person doing it.
    constexpr bool kPauseOnDebug = true;

    watchdog_enable(static_cast<std::uint32_t>(timeout.value() / 1000U), kPauseOnDebug);
}

void PicoWatchdogTimer::feed() noexcept {
    watchdog_update();
}

void PicoSystemController::restart() noexcept {
    // A watchdog set to fire almost immediately, rather than a reset
    // instruction. Same path as every other restart, and the same path that is
    // exercised constantly.
    watchdog_reboot(0, 0, 0);

    while (true) {
        tight_loop_contents();
    }
}

void PicoSystemController::restartIntoBootloader() noexcept {
    // The light is left blinking by the bootloader itself, which is the only
    // sign the device gives that it is waiting for a firmware file.
    reset_usb_boot(1U << pins::kStatusLight, 0);

    while (true) {
        tight_loop_contents();
    }
}

void PicoSystemController::leaveRestartNote(std::uint32_t note) noexcept {
    watchdog_hw->scratch[kNoteRegister] = note;
    watchdog_hw->scratch[kNoteGuardRegister] = kNoteGuardValue;
}

std::uint32_t PicoSystemController::takeRestartNote() noexcept {
    if (watchdog_hw->scratch[kNoteGuardRegister] != kNoteGuardValue) {
        return 0;
    }

    const std::uint32_t note = watchdog_hw->scratch[kNoteRegister];

    // Cleared as it is read, so a note is acted on exactly once and the restart
    // after it returns the device to normal.
    watchdog_hw->scratch[kNoteRegister] = 0;
    watchdog_hw->scratch[kNoteGuardRegister] = 0;

    return note;
}

hal::BoardRole PicoBoardRoleDetector::detectRole() {
    gpio_init(pins::kFirstBoardReceive);
    gpio_set_dir(pins::kFirstBoardReceive, GPIO_IN);

    for (const bool pulledHigh : kProbeSequence) {
        if (pulledHigh) {
            gpio_pull_up(pins::kFirstBoardReceive);
        } else {
            gpio_pull_down(pins::kFirstBoardReceive);
        }

        sleep_ms(kProbeSettleMilliseconds);

        const bool observed = gpio_get(pins::kFirstBoardReceive);
        gpio_disable_pulls(pins::kFirstBoardReceive);

        if (observed != pulledHigh) {
            // Something is driving the line against the pull, so the isolator
            // is connected here: this is the first board.
            return hal::BoardRole::First;
        }
    }

    // The pin followed every pull, so nothing is driving it and this is the
    // other board.
    return hal::BoardRole::Second;
}

void configureSystemClock() noexcept {
    set_sys_clock_khz(ActiveBoardTraits::kSystemClockKilohertz, true);
}

}  // namespace hidswitch::platform::rp2
