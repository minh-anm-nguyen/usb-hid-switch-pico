#include "hidswitch/core/switching/ScreenLayout.hpp"

namespace hidswitch::core::switching {

ScreenCoordinate mapHeightBetweenScreens(ScreenCoordinate height, const ScreenBorder& from,
                                         const ScreenBorder& to) noexcept {
    const ScreenCoordinate sourceExtent = from.extent();
    const ScreenCoordinate targetExtent = to.extent();

    // Uncalibrated, or calibrated identically: the coordinate already means the
    // same height on both screens.
    if (sourceExtent == targetExtent || sourceExtent <= 0) {
        return input::clampToScreen(height);
    }

    if (sourceExtent > targetExtent) {
        // Moving from the taller screen to the shorter one. The full grid maps
        // into the shorter screen's calibrated band, so the pointer lands
        // proportionally within it.
        const std::int64_t scaled =
            static_cast<std::int64_t>(targetExtent) * height / input::kMaximumScreenCoordinate;

        return input::clampToScreen(to.top + scaled);
    }

    // Moving from the shorter screen to the taller one. Only the band the
    // shorter screen actually occupies is meaningful; a height outside it
    // clamps to the nearest end rather than extrapolating past the target's
    // edge, which would place the pointer somewhere the user was not pointing.
    if (height <= from.top) {
        return input::kMinimumScreenCoordinate;
    }

    if (height >= from.bottom) {
        return input::kMaximumScreenCoordinate;
    }

    const std::int64_t scaled = static_cast<std::int64_t>(height - from.top) *
                                input::kMaximumScreenCoordinate / sourceExtent;

    return input::clampToScreen(scaled);
}

}  // namespace hidswitch::core::switching
