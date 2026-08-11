#pragma once

#include <array>
#include <cstdint>

namespace hidswitch::core::input {

/// Turns the raw movement a mouse reports into a movement across the screen
/// grid, applying speed, acceleration and the precision mode.
///
/// Everything here is integer arithmetic in fixed point, where the original
/// used single-precision floats and a square root. The target has no
/// floating-point unit, so each of those operations costs a library call and
/// several hundred cycles — on a path that runs a thousand times a second and
/// shares a core with the USB stack. The visible behaviour is the same curve;
/// fixed point with eight fractional bits resolves the acceleration factor to
/// about four parts in a thousand, which is far below anything a hand can feel.
class MouseMovementScaler {
public:
    /// Fractional bits in the fixed-point factors below. A factor of 256 means
    /// no scaling.
    static constexpr std::int32_t kFractionalBits = 8;
    static constexpr std::int32_t kUnitFactor = 1 << kFractionalBits;

    /// How much the precision mode slows the pointer, as a right shift on the
    /// speed setting. Two means a quarter speed, which is enough to place a
    /// cursor on a single pixel without being unusably slow to cross a screen.
    static constexpr std::int32_t kPrecisionModeShift = 2;

    /// Per-computer movement settings, which differ because two monitors rarely
    /// have the same shape: a wider screen needs a larger horizontal speed for
    /// the pointer to feel the same in both directions.
    struct Settings {
        std::int32_t horizontalSpeed = 16;
        std::int32_t verticalSpeed = 28;
        bool accelerationEnabled = true;
    };

    struct ScaledMovement {
        std::int32_t x = 0;
        std::int32_t y = 0;
    };

    /// The acceleration factor for a movement of the given magnitude, in fixed
    /// point. Exposed separately because it is the part worth testing against
    /// the curve directly.
    [[nodiscard]] static std::int32_t accelerationFactorFor(std::int32_t rawX,
                                                            std::int32_t rawY) noexcept;

    /// Scales a raw movement.
    ///
    /// Acceleration is computed from the magnitude of the two-dimensional
    /// movement rather than from each axis separately. Per-axis acceleration
    /// makes a diagonal drag curve away from the straight line the hand made,
    /// because the smaller component gets a smaller factor.
    [[nodiscard]] static ScaledMovement scale(std::int32_t rawX, std::int32_t rawY,
                                              const Settings& settings,
                                              bool precisionMode) noexcept;

private:
    /// One point on the acceleration curve: a movement magnitude and the factor
    /// applied at it, in fixed point. Between points the factor is interpolated
    /// linearly; outside the ends it is held flat.
    struct CurvePoint {
        std::int32_t magnitude;
        std::int32_t factor;
    };

    /// The curve, gentle at the low end so slow movement stays precise, rising
    /// steeply at the high end so a flick crosses the screen.
    ///
    ///   4 |                                        *
    ///     |                                  *
    ///   3 |
    ///     |                       *
    ///   2 |                *
    ///     |        *
    ///   1 |  *
    ///      -------------------------------------------
    ///          10    20    30    40    50    60    70
    static constexpr std::array<CurvePoint, 7> kCurve{{
        {2, 256},   // 1.00
        {5, 282},   // 1.10
        {15, 358},  // 1.40
        {30, 486},  // 1.90
        {45, 666},  // 2.60
        {60, 870},  // 3.40
        {70, 1024}, // 4.00
    }};
};

}  // namespace hidswitch::core::input
