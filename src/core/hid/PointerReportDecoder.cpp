#include "hidswitch/core/hid/PointerReportDecoder.hpp"

#include "hidswitch/core/hid/ReportValueExtractor.hpp"

namespace hidswitch::core::hid {

namespace {

/// Byte positions in a boot-protocol mouse report.
constexpr std::size_t kBootButtonsOffset = 0;
constexpr std::size_t kBootHorizontalOffset = 1;
constexpr std::size_t kBootVerticalOffset = 2;
constexpr std::size_t kBootWheelOffset = 3;

/// The shortest boot report: buttons and two axes. A fourth byte carries the
/// wheel, which the specification does not require but nearly every mouse
/// sends anyway.
constexpr std::size_t kBootMinimumLength = 3;

}  // namespace

bool PointerReportDecoder::decode(util::Span<const std::byte> reportBody, const MouseProfile& mouse,
                                  std::uint8_t previousButtons,
                                  PointerMovement& destination) noexcept {
    if (!mouse.isPresent) {
        return false;
    }

    destination = PointerMovement{};
    destination.isAbsolutePosition = mouse.reportsAbsolutePosition;

    if (mouse.buttons.isPresent) {
        destination.buttons =
            static_cast<std::uint8_t>(readUnsignedValue(reportBody, mouse.buttons));
    } else {
        // A few devices report movement and no buttons at all. Carrying the
        // previous state over stops a drag being released by the act of moving.
        destination.buttons = previousButtons;
    }

    destination.deltaX = readValue(reportBody, mouse.moveX);
    destination.deltaY = readValue(reportBody, mouse.moveY);
    destination.wheel = readValue(reportBody, mouse.wheel);
    destination.pan = readValue(reportBody, mouse.pan);

    return true;
}

bool PointerReportDecoder::decodeBootProtocol(util::Span<const std::byte> reportBody,
                                              PointerMovement& destination) noexcept {
    if (reportBody.size() < kBootMinimumLength) {
        return false;
    }

    destination = PointerMovement{};
    destination.buttons = static_cast<std::uint8_t>(reportBody[kBootButtonsOffset]);
    destination.deltaX = static_cast<std::int8_t>(reportBody[kBootHorizontalOffset]);
    destination.deltaY = static_cast<std::int8_t>(reportBody[kBootVerticalOffset]);

    // Beyond what the boot protocol promises, but almost every mouse sends it
    // and ignoring it would lose scrolling on any device forced into boot mode.
    if (reportBody.size() > kBootWheelOffset) {
        destination.wheel = static_cast<std::int8_t>(reportBody[kBootWheelOffset]);
    }

    return true;
}

}  // namespace hidswitch::core::hid
