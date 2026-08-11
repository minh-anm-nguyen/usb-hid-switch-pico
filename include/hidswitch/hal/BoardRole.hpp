#pragma once

#include <cstdint>
#include <string_view>

namespace hidswitch::hal {

/// Which of the two boards this firmware is running on.
///
/// Both boards run the same image — there is no separate build for each, and no
/// jumper to set. A board works out which one it is at start-up by looking at
/// whether the serial receive line is being driven, which only one of them ever
/// sees. Shipping one image rather than two removes a whole class of mistake:
/// there is no way to flash the wrong one, and an update that reaches one board
/// necessarily fits the other.
enum class BoardRole : std::uint8_t {
    /// The board whose serial receive line is driven. Conventionally the one
    /// with the keyboard attached, and the output selected at power-on.
    First = 0,

    /// The other one.
    Second = 1,
};

/// The board that is not this one.
[[nodiscard]] constexpr BoardRole otherRole(BoardRole role) noexcept {
    return role == BoardRole::First ? BoardRole::Second : BoardRole::First;
}

/// The role as an index into the two-element arrays that hold per-board and
/// per-computer state.
[[nodiscard]] constexpr std::size_t toIndex(BoardRole role) noexcept {
    return static_cast<std::size_t>(role);
}

[[nodiscard]] constexpr std::string_view describe(BoardRole role) noexcept {
    return role == BoardRole::First ? "first" : "second";
}

/// Works out which board this is.
///
/// An interface rather than a function because the answer comes from a pin
/// probing sequence that cannot run on a host, and because a test needs to be
/// able to say "pretend we are the second board".
class IBoardRoleDetector {
public:
    IBoardRoleDetector() = default;
    IBoardRoleDetector(const IBoardRoleDetector&) = delete;
    IBoardRoleDetector& operator=(const IBoardRoleDetector&) = delete;

    virtual ~IBoardRoleDetector() = default;

    [[nodiscard]] virtual BoardRole detectRole() = 0;

protected:
    IBoardRoleDetector(IBoardRoleDetector&&) = default;
    IBoardRoleDetector& operator=(IBoardRoleDetector&&) = default;
};

}  // namespace hidswitch::hal
