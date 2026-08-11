#pragma once

#include "hidswitch/util/Time.hpp"

namespace hidswitch::hal {

/// The passage of time.
///
/// Read once per pass of each loop and handed to everything that needs it, so
/// that a whole pass works from one consistent instant. Behind an interface
/// because a test that had to wait for real time to pass would take four
/// minutes to check the screensaver's idle threshold.
class ISystemClock {
public:
    ISystemClock() = default;
    ISystemClock(const ISystemClock&) = delete;
    ISystemClock& operator=(const ISystemClock&) = delete;

    virtual ~ISystemClock() = default;

    /// Microseconds since the device started. Monotonic: it never goes
    /// backwards and is never adjusted.
    [[nodiscard]] virtual util::Microseconds now() const noexcept = 0;

protected:
    ISystemClock(ISystemClock&&) = default;
    ISystemClock& operator=(ISystemClock&&) = default;
};

}  // namespace hidswitch::hal
