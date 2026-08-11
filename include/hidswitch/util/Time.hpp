#pragma once

#include "hidswitch/util/StrongType.hpp"

#include <cstdint>

namespace hidswitch::util {

struct MicrosecondsTag;

/// A duration, or a timestamp measured from an unspecified origin.
///
/// Microseconds are the natural unit here: the RP2 timer counts them directly,
/// the scheduler's fastest task runs every 500 of them, and the screensaver's
/// longest interval is minutes — a 64-bit count of microseconds spans both ends
/// comfortably without ever overflowing in the lifetime of the device.
using Microseconds = StrongType<std::uint64_t, MicrosecondsTag>;

/// Builds a duration from a count of microseconds.
[[nodiscard]] constexpr Microseconds microseconds(std::uint64_t count) noexcept {
    return Microseconds(count);
}

/// Builds a duration from a count of milliseconds.
[[nodiscard]] constexpr Microseconds milliseconds(std::uint64_t count) noexcept {
    return Microseconds(count * 1000U);
}

/// Builds a duration from a count of seconds.
[[nodiscard]] constexpr Microseconds seconds(std::uint64_t count) noexcept {
    return Microseconds(count * 1000000U);
}

/// Converts a repetition rate into the interval between repetitions, which is
/// how the scheduler stores it. A rate of zero means "as often as possible" and
/// maps to a zero interval, so such a task runs on every pass of its loop.
[[nodiscard]] constexpr Microseconds intervalFromHertz(std::uint32_t rate) noexcept {
    return rate == 0 ? Microseconds(0) : Microseconds(1000000U / rate);
}

/// The interval meaning "run on every pass of the scheduling loop", used by the
/// USB tasks that must be serviced as fast as the core can manage.
inline constexpr Microseconds kRunEveryPass = Microseconds(0);

}  // namespace hidswitch::util
