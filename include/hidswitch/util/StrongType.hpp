#pragma once

#include <type_traits>

namespace hidswitch::util {

/// Wraps a primitive so that values with different meanings stop being
/// interchangeable.
///
/// Most of the quantities this firmware moves around are plain integers:
/// microseconds, screen coordinates, bit offsets, flash addresses. Left as
/// integers they all convert to one another silently, and passing a coordinate
/// where a duration was expected compiles cleanly and misbehaves at run time.
/// Wrapping them in distinct types costs nothing at run time — the wrapper is
/// the size of what it holds and every operation is constexpr and inline — but
/// makes those mix-ups a compile error.
///
/// `Tag` exists only to make two instantiations distinct types; it is never
/// defined, only named.
template <typename Underlying, typename Tag>
class StrongType {
    static_assert(std::is_arithmetic_v<Underlying>, "StrongType wraps arithmetic types");

public:
    using UnderlyingType = Underlying;

    constexpr StrongType() noexcept = default;

    /// Explicit so that a raw number never becomes a typed quantity by
    /// accident; that implicit step is exactly what the type is preventing.
    constexpr explicit StrongType(Underlying value) noexcept : value_(value) {}

    /// The wrapped number, for the boundaries where a raw value is genuinely
    /// needed: hardware registers, the wire format, arithmetic with literals.
    [[nodiscard]] constexpr Underlying value() const noexcept { return value_; }

    friend constexpr bool operator==(StrongType left, StrongType right) noexcept {
        return left.value_ == right.value_;
    }

    friend constexpr bool operator!=(StrongType left, StrongType right) noexcept {
        return !(left == right);
    }

    friend constexpr bool operator<(StrongType left, StrongType right) noexcept {
        return left.value_ < right.value_;
    }

    friend constexpr bool operator>(StrongType left, StrongType right) noexcept {
        return right < left;
    }

    friend constexpr bool operator<=(StrongType left, StrongType right) noexcept {
        return !(right < left);
    }

    friend constexpr bool operator>=(StrongType left, StrongType right) noexcept {
        return !(left < right);
    }

    // Adding two of the same quantity, or scaling one by a bare number, both
    // stay within the type. Multiplying two of them would not — microseconds
    // squared is meaningless — so that operator is deliberately absent.

    friend constexpr StrongType operator+(StrongType left, StrongType right) noexcept {
        return StrongType(static_cast<Underlying>(left.value_ + right.value_));
    }

    friend constexpr StrongType operator-(StrongType left, StrongType right) noexcept {
        return StrongType(static_cast<Underlying>(left.value_ - right.value_));
    }

    friend constexpr StrongType operator*(StrongType left, Underlying factor) noexcept {
        return StrongType(static_cast<Underlying>(left.value_ * factor));
    }

    friend constexpr StrongType operator/(StrongType left, Underlying divisor) noexcept {
        return StrongType(static_cast<Underlying>(left.value_ / divisor));
    }

    constexpr StrongType& operator+=(StrongType other) noexcept {
        value_ = static_cast<Underlying>(value_ + other.value_);
        return *this;
    }

    constexpr StrongType& operator-=(StrongType other) noexcept {
        value_ = static_cast<Underlying>(value_ - other.value_);
        return *this;
    }

private:
    Underlying value_{};
};

}  // namespace hidswitch::util
