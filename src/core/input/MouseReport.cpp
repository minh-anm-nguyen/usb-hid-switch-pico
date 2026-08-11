#include "hidswitch/core/input/MouseReport.hpp"

namespace hidswitch::core::input {

namespace {

/// Narrows a screen coordinate to what the report carries. Coordinates are
/// already clamped to the grid, which fits in a signed sixteen-bit value, so
/// this only ever discards range that cannot occur.
[[nodiscard]] constexpr std::int16_t toReportCoordinate(ScreenCoordinate value) noexcept {
    return static_cast<std::int16_t>(clampToScreen(value));
}

}  // namespace

MouseReport MouseReport::atPosition(ScreenPosition position, std::uint8_t buttons) noexcept {
    MouseReport report;
    report.setButtons(buttons);
    report.setHorizontal(toReportCoordinate(position.x));
    report.setVertical(toReportCoordinate(position.y));
    report.setMode(PointerMode::Absolute);
    return report;
}

MouseReport MouseReport::ofMovement(std::int16_t deltaX, std::int16_t deltaY,
                                    std::uint8_t buttons) noexcept {
    MouseReport report;
    report.setButtons(buttons);
    report.setHorizontal(deltaX);
    report.setVertical(deltaY);
    report.setMode(PointerMode::Relative);
    return report;
}

std::uint8_t MouseReport::buttons() const noexcept {
    return static_cast<std::uint8_t>(bytes_[kButtonsOffset]);
}

void MouseReport::setButtons(std::uint8_t buttons) noexcept {
    bytes_[kButtonsOffset] = static_cast<std::byte>(buttons);
}

std::int16_t MouseReport::horizontal() const noexcept {
    return util::readLittleEndian<std::int16_t>(wireBytes(), kHorizontalOffset);
}

void MouseReport::setHorizontal(std::int16_t value) noexcept {
    util::writeLittleEndian<std::int16_t>(util::Span<std::byte>(bytes_), kHorizontalOffset, value);
}

std::int16_t MouseReport::vertical() const noexcept {
    return util::readLittleEndian<std::int16_t>(wireBytes(), kVerticalOffset);
}

void MouseReport::setVertical(std::int16_t value) noexcept {
    util::writeLittleEndian<std::int16_t>(util::Span<std::byte>(bytes_), kVerticalOffset, value);
}

std::int8_t MouseReport::wheel() const noexcept {
    return static_cast<std::int8_t>(bytes_[kWheelOffset]);
}

void MouseReport::setWheel(std::int8_t value) noexcept {
    bytes_[kWheelOffset] = static_cast<std::byte>(value);
}

std::int8_t MouseReport::pan() const noexcept {
    return static_cast<std::int8_t>(bytes_[kPanOffset]);
}

void MouseReport::setPan(std::int8_t value) noexcept {
    bytes_[kPanOffset] = static_cast<std::byte>(value);
}

PointerMode MouseReport::mode() const noexcept {
    return static_cast<PointerMode>(bytes_[kModeOffset]);
}

void MouseReport::setMode(PointerMode mode) noexcept {
    bytes_[kModeOffset] = static_cast<std::byte>(mode);
}

bool MouseReport::isIdle() const noexcept {
    // An absolute report always says something, since it states where the
    // pointer is; only a relative report with nothing in it is empty.
    if (mode() == PointerMode::Absolute) {
        return false;
    }

    return buttons() == 0 && horizontal() == 0 && vertical() == 0 && wheel() == 0 && pan() == 0;
}

MouseReport MouseReport::fromWireBytes(util::Span<const std::byte> bytes) noexcept {
    MouseReport report;

    if (bytes.size() < kWireSize) {
        return report;
    }

    for (std::size_t index = 0; index < kWireSize; ++index) {
        report.bytes_[index] = bytes[index];
    }

    return report;
}

}  // namespace hidswitch::core::input
