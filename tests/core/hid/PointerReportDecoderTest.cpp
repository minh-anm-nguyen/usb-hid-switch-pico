// Covers reading a report from a pointing device.

#include <doctest.h>

#include "SampleDescriptors.hpp"

#include "hidswitch/core/hid/InterfaceProfileBuilder.hpp"
#include "hidswitch/core/hid/PointerReportDecoder.hpp"
#include "hidswitch/core/hid/ReportDescriptorParser.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace {

using namespace hidswitch::core::hid;
using namespace hidswitch::testing;
using hidswitch::util::Span;

class Report {
public:
    Report(std::initializer_list<std::uint8_t> values) {
        storage_.reserve(values.size());
        for (const std::uint8_t value : values) {
            storage_.push_back(static_cast<std::byte>(value));
        }
    }

    [[nodiscard]] Span<const std::byte> span() const {
        return Span<const std::byte>(storage_.data(), storage_.size());
    }

private:
    std::vector<std::byte> storage_;
};

/// The pointer profile a descriptor produces.
template <std::size_t Length>
MouseProfile profileFrom(const DescriptorBytes<Length>& descriptor) {
    static ReportDescriptorParser parser;
    static InterfaceProfileBuilder builder;

    builder.build(parser, descriptor.span());

    return builder.profile().mouse;
}

}  // namespace

TEST_SUITE("hid.pointer-decoder") {

TEST_CASE("a boot mouse report decodes to buttons and two movements") {
    const MouseProfile mouse = profileFrom(kBootMouseDescriptor);
    const Report report{0b0000'0011, 0xFB, 0x0A};

    PointerMovement movement;
    REQUIRE(PointerReportDecoder::decode(report.span(), mouse, 0, movement));

    CHECK(movement.buttons == 0b11);
    CHECK(movement.deltaX == -5);
    CHECK(movement.deltaY == 10);
    CHECK_FALSE(movement.isAbsolutePosition);
}

TEST_CASE("a report from a device with scroll wheels decodes them too") {
    const MouseProfile mouse = profileFrom(kCompositeKeyboardAndMouseDescriptor);

    // Five buttons and padding, two sixteen-bit axes, then the two wheels. The
    // report ID has already been stripped.
    const Report report{0x01, 0x10, 0x00, 0xF0, 0xFF, 0xFE, 0x02};

    PointerMovement movement;
    REQUIRE(PointerReportDecoder::decode(report.span(), mouse, 0, movement));

    CHECK(movement.buttons == 1);
    CHECK(movement.deltaX == 16);
    CHECK(movement.deltaY == -16);
    CHECK(movement.wheel == -2);
    CHECK(movement.pan == 2);
}

TEST_CASE("an absolute pointing device says so") {
    const MouseProfile mouse = profileFrom(kBootMouseDescriptor);
    MouseProfile tablet = mouse;
    tablet.reportsAbsolutePosition = true;

    const Report report{0x00, 0x00, 0x00};

    PointerMovement movement;
    REQUIRE(PointerReportDecoder::decode(report.span(), tablet, 0, movement));

    CHECK(movement.isAbsolutePosition);
}

TEST_CASE("an interface with no pointer decodes nothing") {
    const MouseProfile absent;
    const Report report{0x01, 0x02, 0x03};

    PointerMovement movement;
    CHECK_FALSE(PointerReportDecoder::decode(report.span(), absent, 0, movement));
}

TEST_CASE("a device that reports no buttons keeps the ones already held") {
    // Otherwise a drag would be released by the act of moving the mouse.
    MouseProfile movementOnly;
    movementOnly.isPresent = true;
    movementOnly.moveX.isPresent = true;
    movementOnly.moveX.bitOffset = 0;
    movementOnly.moveX.bitCount = 8;
    movementOnly.moveX.isSigned = true;

    const Report report{0x05};

    PointerMovement movement;
    REQUIRE(PointerReportDecoder::decode(report.span(), movementOnly, 0x02, movement));

    CHECK(movement.buttons == 0x02);
    CHECK(movement.deltaX == 5);
}

TEST_CASE("a boot-protocol report is read by its fixed layout") {
    // Used when the interface was switched to boot mode, where the descriptor
    // no longer describes what arrives.
    const Report report{0x04, 0xFF, 0x01, 0xFF};

    PointerMovement movement;
    REQUIRE(PointerReportDecoder::decodeBootProtocol(report.span(), movement));

    CHECK(movement.buttons == 0x04);
    CHECK(movement.deltaX == -1);
    CHECK(movement.deltaY == 1);
    CHECK(movement.wheel == -1);
}

TEST_CASE("a boot report without a wheel byte is still read") {
    // The specification does not promise one, even though almost every mouse
    // sends it.
    const Report report{0x00, 0x0A, 0x0B};

    PointerMovement movement;
    REQUIRE(PointerReportDecoder::decodeBootProtocol(report.span(), movement));

    CHECK(movement.deltaX == 10);
    CHECK(movement.deltaY == 11);
    CHECK(movement.wheel == 0);
}

TEST_CASE("a boot report that is too short is refused") {
    const Report report{0x00, 0x01};

    PointerMovement movement;
    CHECK_FALSE(PointerReportDecoder::decodeBootProtocol(report.span(), movement));
}

TEST_CASE("a report that changes nothing is recognised as idle") {
    // Composite keyboards that expose a pointer interface send these constantly
    // while typing, and forwarding them would produce a stream of pointer
    // reports that say nothing — and, on an absolute pointer, would fight with
    // wherever the user has actually put the cursor.
    PointerMovement movement;
    movement.buttons = 0x01;

    CHECK(movement.isIdle(0x01));
    CHECK_FALSE(movement.isIdle(0x00));

    movement.deltaX = 1;
    CHECK_FALSE(movement.isIdle(0x01));
}

}  // TEST_SUITE("hid.pointer-decoder")
