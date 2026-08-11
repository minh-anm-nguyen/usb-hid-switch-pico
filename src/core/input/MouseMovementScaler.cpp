#include "hidswitch/core/input/MouseMovementScaler.hpp"

#include <cstddef>

namespace hidswitch::core::input {

namespace {

/// Integer square root by the bitwise digit-by-digit method.
///
/// Exact for every input, needs no floating point, and runs in a fixed sixteen
/// iterations — which matters on a part where the software square root routine
/// costs several hundred cycles on a path that runs a thousand times a second.
[[nodiscard]] constexpr std::uint32_t integerSquareRoot(std::uint32_t value) noexcept {
    std::uint32_t remainder = value;
    std::uint32_t root = 0;
    std::uint32_t bit = std::uint32_t{1} << 30U;

    while (bit > remainder) {
        bit >>= 2U;
    }

    while (bit != 0) {
        if (remainder >= root + bit) {
            remainder -= root + bit;
            root = (root >> 1U) + bit;
        } else {
            root >>= 1U;
        }

        bit >>= 2U;
    }

    return root;
}

/// Multiplies by a fixed-point factor, rounding to nearest rather than towards
/// zero. Truncating instead would bias every movement slightly towards the
/// origin, and over a screen's width that bias is visible.
///
/// The rounding is done on the magnitude and the sign reapplied afterwards.
/// Rounding the signed value directly is not symmetric — an arithmetic shift
/// rounds towards negative infinity, so a movement of exactly half a unit comes
/// out one larger going left than going right, and the pointer drifts.
[[nodiscard]] constexpr std::int32_t applyFactor(std::int32_t value, std::int32_t factor) noexcept {
    const std::int64_t scaled = static_cast<std::int64_t>(value) * factor;
    const bool isNegative = scaled < 0;
    const std::int64_t magnitude = isNegative ? -scaled : scaled;

    const std::int64_t rounded = (magnitude + (MouseMovementScaler::kUnitFactor / 2)) >>
                                 MouseMovementScaler::kFractionalBits;

    return static_cast<std::int32_t>(isNegative ? -rounded : rounded);
}

}  // namespace

std::int32_t MouseMovementScaler::accelerationFactorFor(std::int32_t rawX,
                                                        std::int32_t rawY) noexcept {
    if (rawX == 0 && rawY == 0) {
        return kUnitFactor;
    }

    const auto squaredMagnitude = static_cast<std::uint32_t>(
        static_cast<std::int64_t>(rawX) * rawX + static_cast<std::int64_t>(rawY) * rawY);
    const auto magnitude = static_cast<std::int32_t>(integerSquareRoot(squaredMagnitude));

    // Below the first point and above the last, the curve is held flat. Without
    // that, slow movement would be scaled down towards zero and a fast flick
    // would accelerate without limit.
    if (magnitude <= kCurve.front().magnitude) {
        return kCurve.front().factor;
    }

    if (magnitude >= kCurve.back().magnitude) {
        return kCurve.back().factor;
    }

    for (std::size_t index = 0; index + 1 < kCurve.size(); ++index) {
        const CurvePoint& lower = kCurve[index];
        const CurvePoint& upper = kCurve[index + 1];

        if (magnitude >= upper.magnitude) {
            continue;
        }

        const std::int32_t magnitudeSpan = upper.magnitude - lower.magnitude;
        const std::int32_t factorSpan = upper.factor - lower.factor;
        const std::int32_t travelled = magnitude - lower.magnitude;

        return lower.factor + (factorSpan * travelled) / magnitudeSpan;
    }

    // Unreachable: the magnitude was shown to lie strictly between the ends.
    return kUnitFactor;
}

MouseMovementScaler::ScaledMovement MouseMovementScaler::scale(std::int32_t rawX, std::int32_t rawY,
                                                               const Settings& settings,
                                                               bool precisionMode) noexcept {
    const std::int32_t accelerationFactor =
        settings.accelerationEnabled ? accelerationFactorFor(rawX, rawY) : kUnitFactor;

    const std::int32_t shift = precisionMode ? kPrecisionModeShift : 0;
    const std::int32_t horizontalSpeed = settings.horizontalSpeed >> shift;
    const std::int32_t verticalSpeed = settings.verticalSpeed >> shift;

    return ScaledMovement{applyFactor(rawX * horizontalSpeed, accelerationFactor),
                          applyFactor(rawY * verticalSpeed, accelerationFactor)};
}

}  // namespace hidswitch::core::input
