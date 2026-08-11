#pragma once

#include "hidswitch/hal/BoardRole.hpp"

#include <cstdint>

namespace hidswitch::platform::rp2 {

/// Which pin does what on the board.
///
/// The two boards are physically identical and run the same firmware image, but
/// they are wired to opposite ends of the serial link, so each uses a different
/// pair of pins for it. Which pair is chosen from the role the board works out
/// at start-up.
namespace pins {

/// The light on the board.
inline constexpr std::uint32_t kStatusLight = 25;

/// D+ of the software USB host port. D- is the pin after it; the PIO program
/// requires the two to be adjacent.
inline constexpr std::uint32_t kUsbHostDataPlus = 14;

/// Serial pins for the first board.
inline constexpr std::uint32_t kFirstBoardReceive = 13;
inline constexpr std::uint32_t kFirstBoardTransmit = 12;

/// Serial pins for the second board.
inline constexpr std::uint32_t kSecondBoardReceive = 17;
inline constexpr std::uint32_t kSecondBoardTransmit = 16;

/// The receive pin this board should use.
[[nodiscard]] constexpr std::uint32_t receiveFor(hal::BoardRole role) noexcept {
    return role == hal::BoardRole::First ? kFirstBoardReceive : kSecondBoardReceive;
}

/// The transmit pin this board should use.
[[nodiscard]] constexpr std::uint32_t transmitFor(hal::BoardRole role) noexcept {
    return role == hal::BoardRole::First ? kFirstBoardTransmit : kSecondBoardTransmit;
}

}  // namespace pins

/// Serial link settings, which both boards must agree on exactly.
namespace serial {

/// Fast enough that a mouse report crosses the link in well under the interval
/// between reports, so the pointer on the far computer does not lag behind the
/// hand. Chosen as an exact divisor of the peripheral clock, so the two boards'
/// bit rates match to the last decimal rather than drifting apart over a long
/// frame.
inline constexpr std::uint32_t kBaudRate = 3'686'400;

inline constexpr std::uint32_t kDataBits = 8;
inline constexpr std::uint32_t kStopBits = 1;

}  // namespace serial

}  // namespace hidswitch::platform::rp2
