// Covers recognising what a HID interface actually offers.
//
// The parser says what a descriptor contains; this decides which parts of it
// are a mouse, which are a keyboard, and where each value sits. Getting it wrong
// is how a device ends up half-working — a keyboard whose modifiers register but
// whose keys do not, a mouse that scrolls but does not move.

#include <doctest.h>

#include "SampleDescriptors.hpp"

#include "hidswitch/core/hid/HidInterfaceProfile.hpp"
#include "hidswitch/core/hid/HidUsage.hpp"
#include "hidswitch/core/hid/InterfaceProfileBuilder.hpp"
#include "hidswitch/core/hid/ReportDescriptorParser.hpp"

#include <cstdint>

namespace {

using namespace hidswitch::core::hid;
using namespace hidswitch::testing;

/// Parses a descriptor and hands back the profile it produces, which is how
/// every caller outside the tests uses these two classes together.
class ProfiledInterface {
public:
    template <std::size_t Length>
    explicit ProfiledInterface(const DescriptorBytes<Length>& descriptor) {
        summary = builder_.build(parser_, descriptor.span());
    }

    [[nodiscard]] const HidInterfaceProfile& profile() const { return builder_.profile(); }

    ReportDescriptorParser::Summary summary{};

private:
    ReportDescriptorParser parser_;
    InterfaceProfileBuilder builder_;
};

}  // namespace

TEST_SUITE("hid.profile-builder") {

TEST_CASE("a boot keyboard is recognised with its modifier byte and key slots") {
    const ProfiledInterface interface{kBootKeyboardDescriptor};
    const HidInterfaceProfile& profile = interface.profile();

    REQUIRE(profile.keyboards.size() == 1);
    const KeyboardProfile& keyboard = profile.keyboards[0];

    CHECK(keyboard.isPresent);
    CHECK(keyboard.modifiers.isPresent);
    CHECK(keyboard.modifiers.bitOffset == 0);
    CHECK(keyboard.modifiers.bitCount == 8);
    CHECK_FALSE(keyboard.usesKeyMatrix);

    SUBCASE("six keycode slots, skipping the reserved byte") {
        REQUIRE(keyboard.keyArrayByteOffsets.size() == 6);
        CHECK(keyboard.keyArrayByteOffsets[0] == 2);
        CHECK(keyboard.keyArrayByteOffsets[5] == 7);
    }

    SUBCASE("no pointing device is claimed") {
        CHECK_FALSE(profile.mouse.isPresent);
        CHECK_FALSE(profile.usesReportIds);
    }
}

TEST_CASE("the modifier byte is found by its usage range, not its position") {
    // Not every keyboard puts the modifiers first, and the field is otherwise
    // indistinguishable from any other eight-bit bitmap.
    const ProfiledInterface interface{kBootKeyboardDescriptor};
    const KeyboardProfile& keyboard = interface.profile().keyboards[0];

    CHECK(keyboard.modifiers.isPresent);
    CHECK_FALSE(keyboard.modifiers.isSigned);
}

TEST_CASE("a boot mouse is recognised with buttons and both axes") {
    const ProfiledInterface interface{kBootMouseDescriptor};
    const MouseProfile& mouse = interface.profile().mouse;

    CHECK(mouse.isPresent);
    CHECK(mouse.moveX.isPresent);
    CHECK(mouse.moveX.bitOffset == 8);
    CHECK(mouse.moveX.bitCount == 8);
    CHECK(mouse.moveX.isSigned);
    CHECK(mouse.moveY.isPresent);
    CHECK(mouse.moveY.bitOffset == 16);
    CHECK_FALSE(mouse.reportsAbsolutePosition);
    CHECK(interface.profile().keyboards.empty());
}

TEST_CASE("padding after the buttons is folded into the button field") {
    // The boot mouse declares three button bits and five constant ones. Several
    // mice report their extra buttons in those five bits regardless of having
    // declared them as padding, so reading the whole byte picks them up; on a
    // mouse that genuinely leaves them clear it reads zeroes and changes
    // nothing.
    const ProfiledInterface interface{kBootMouseDescriptor};
    const MouseProfile& mouse = interface.profile().mouse;

    CHECK(mouse.buttons.isPresent);
    CHECK(mouse.buttons.bitOffset == 0);
    CHECK(mouse.buttons.bitCount == 8);
}

TEST_CASE("an absolute pointing device is told apart from a mouse") {
    // Only the axes say so. A graphics tablet and a mouse declare the same
    // application collection, and the difference is whether X is relative.
    constexpr auto tablet = descriptorOf(
        0x05, 0x01,        // Usage Page (Generic Desktop)
        0x09, 0x02,        // Usage (Mouse)
        0xA1, 0x01,        // Collection (Application)
        0x09, 0x01,        //   Usage (Pointer)
        0xA1, 0x00,        //   Collection (Physical)
        0x05, 0x09,        //     Usage Page (Button)
        0x19, 0x01,        //     Usage Minimum (Button 1)
        0x29, 0x03,        //     Usage Maximum (Button 3)
        0x15, 0x00,        //     Logical Minimum (0)
        0x25, 0x01,        //     Logical Maximum (1)
        0x95, 0x03,        //     Report Count (3)
        0x75, 0x01,        //     Report Size (1)
        0x81, 0x02,        //     Input (Data, Variable, Absolute)
        0x95, 0x01,        //     Report Count (1)
        0x75, 0x05,        //     Report Size (5)
        0x81, 0x03,        //     Input (Constant)
        0x05, 0x01,        //     Usage Page (Generic Desktop)
        0x09, 0x30,        //     Usage (X)
        0x09, 0x31,        //     Usage (Y)
        0x15, 0x00,        //     Logical Minimum (0)
        0x26, 0xFF, 0x7F,  //     Logical Maximum (32767)
        0x75, 0x10,        //     Report Size (16)
        0x95, 0x02,        //     Report Count (2)
        0x81, 0x02,        //     Input (Data, Variable, Absolute)
        0xC0,              //   End Collection
        0xC0               // End Collection
    );

    const ProfiledInterface interface{tablet};

    CHECK(interface.profile().mouse.reportsAbsolutePosition);
}

TEST_CASE("a composite receiver yields both a keyboard and a mouse") {
    const ProfiledInterface interface{kCompositeKeyboardAndMouseDescriptor};
    const HidInterfaceProfile& profile = interface.profile();

    CHECK(profile.usesReportIds);
    REQUIRE(profile.keyboards.size() == 1);
    CHECK(profile.keyboards[0].reportId == 1);
    CHECK(profile.mouse.isPresent);
    CHECK(profile.mouse.reportId == 2);
}

TEST_CASE("each report ID is routed to the kind of report it carries") {
    // What decides which decoder an arriving report is handed to.
    const ProfiledInterface interface{kCompositeKeyboardAndMouseDescriptor};
    const HidInterfaceProfile& profile = interface.profile();

    CHECK(profile.kindOfReport(1) == ReportKind::Keyboard);
    CHECK(profile.kindOfReport(2) == ReportKind::Mouse);
    CHECK(profile.kindOfReport(9) == ReportKind::Unknown);
}

TEST_CASE("a mouse under a report ID has its values placed correctly") {
    const ProfiledInterface interface{kCompositeKeyboardAndMouseDescriptor};
    const MouseProfile& mouse = interface.profile().mouse;

    // Five buttons plus three bits of padding, then two sixteen-bit axes, then
    // the two scroll wheels. Offsets exclude the report ID byte, which is
    // stripped before decoding.
    CHECK(mouse.buttons.bitOffset == 0);
    CHECK(mouse.buttons.bitCount == 8);
    CHECK(mouse.moveX.bitOffset == 8);
    CHECK(mouse.moveX.bitCount == 16);
    CHECK(mouse.moveY.bitOffset == 24);
    CHECK(mouse.wheel.isPresent);
    CHECK(mouse.wheel.bitOffset == 40);
    CHECK(mouse.pan.isPresent);
    CHECK(mouse.pan.bitOffset == 48);
}

TEST_CASE("an N-key rollover matrix is recognised alongside the modifiers") {
    const ProfiledInterface interface{kNkroKeyboardDescriptor};

    REQUIRE(interface.profile().keyboards.size() == 1);
    const KeyboardProfile& keyboard = interface.profile().keyboards[0];

    CHECK(keyboard.usesKeyMatrix);
    CHECK(keyboard.keyMatrix.bitOffset == 8);
    CHECK(keyboard.keyMatrix.bitCount == 240);
    CHECK(keyboard.keyMatrixFirstUsage == 0);
    CHECK(keyboard.keyMatrixLastUsage == 239);
    CHECK(keyboard.modifiers.isPresent);
    CHECK(keyboard.keyArrayByteOffsets.empty());
}

TEST_CASE("media keys reported as an array are recognised") {
    const ProfiledInterface interface{kConsumerControlArrayDescriptor};
    const ConsumerControlProfile& consumer = interface.profile().consumerControl;

    CHECK(consumer.isPresent);
    CHECK(consumer.isArray);
    CHECK_FALSE(consumer.isBitmap);
    CHECK(consumer.reportId == 4);
    CHECK(consumer.arrayValue.bitCount == 16);
    CHECK(interface.profile().kindOfReport(4) == ReportKind::ConsumerControl);
}

TEST_CASE("media keys reported as a bitmap map bit position to usage") {
    const ProfiledInterface interface{kConsumerControlBitmapDescriptor};
    const ConsumerControlProfile& consumer = interface.profile().consumerControl;

    CHECK(consumer.isPresent);
    CHECK(consumer.isBitmap);
    CHECK_FALSE(consumer.isArray);
    CHECK(consumer.usageByBit[0] == 0x00B5);  // Scan Next Track
    CHECK(consumer.usageByBit[1] == 0x00B6);  // Scan Previous Track
    CHECK(consumer.usageByBit[2] == 0x00CD);  // Play/Pause
    CHECK(consumer.usageByBit[3] == 0x00E2);  // Mute
    CHECK(consumer.usageByBit[4] == 0x00E9);  // Volume Up
    CHECK(consumer.usageByBit[5] == 0x00EA);  // Volume Down
}

TEST_CASE("the power keys are recognised") {
    const ProfiledInterface interface{kSystemControlDescriptor};
    const SystemControlProfile& system = interface.profile().systemControl;

    CHECK(system.isPresent);
    CHECK(system.isArray);
    CHECK(system.reportId == 6);
    CHECK(interface.profile().kindOfReport(6) == ReportKind::SystemControl);
}

TEST_CASE("a keyboard that also declares a mouse yields both") {
    // Programmable keyboards running open firmware do this. The interface
    // announces itself as a keyboard, yet a pointing device hides inside it,
    // and treating the interface protocol as the whole answer misses it.
    const ProfiledInterface interface{kKeyboardWithIntegratedMouseDescriptor};
    const HidInterfaceProfile& profile = interface.profile();

    REQUIRE(profile.keyboards.size() == 1);
    CHECK(profile.keyboards[0].reportId == 1);
    CHECK(profile.keyboards[0].keyArrayByteOffsets.size() == 6);

    CHECK(profile.mouse.isPresent);
    CHECK(profile.mouse.reportId == 2);
    CHECK(profile.mouse.buttons.bitCount == 8);
    CHECK(profile.mouse.moveX.bitOffset == 8);
}

TEST_CASE("a collection with nothing readable in it is dropped") {
    // A keyboard collection that declares neither modifiers nor key slots nor a
    // matrix carries nothing decodable, whatever it claims to be. Dropping it
    // here saves every later stage from testing for the case.
    constexpr auto emptyKeyboard = descriptorOf(
        0x05, 0x01,        // Usage Page (Generic Desktop)
        0x09, 0x06,        // Usage (Keyboard)
        0xA1, 0x01,        // Collection (Application)
        0x05, 0x07,        //   Usage Page (Keyboard)
        0x75, 0x08,        //   Report Size (8)
        0x95, 0x01,        //   Report Count (1)
        0x81, 0x03,        //   Input (Constant) -- padding only
        0xC0               // End Collection
    );

    const ProfiledInterface interface{emptyKeyboard};

    CHECK(interface.profile().keyboards.empty());
    CHECK(interface.profile().isEmpty());
}

TEST_CASE("a vendor-defined collection is ignored without disturbing anything") {
    constexpr auto vendorBlock = descriptorOf(
        0x06, 0x00, 0xFF,  // Usage Page (Vendor Defined)
        0x09, 0x01,        // Usage (Vendor)
        0xA1, 0x01,        // Collection (Application)
        0x85, 0x07,        //   Report ID (7)
        0x15, 0x00,        //   Logical Minimum (0)
        0x26, 0xFF, 0x00,  //   Logical Maximum (255)
        0x75, 0x08,        //   Report Size (8)
        0x95, 0x20,        //   Report Count (32)
        0x09, 0x01,        //   Usage (Vendor)
        0x81, 0x02,        //   Input (Data, Variable, Absolute)
        0xC0               // End Collection
    );

    const ProfiledInterface interface{vendorBlock};

    CHECK(interface.profile().isEmpty());
    CHECK(interface.profile().kindOfReport(7) == ReportKind::Unknown);
}

TEST_CASE("a single keyboard answers for any report ID") {
    // Several wireless receivers declare one ID in their descriptor and send
    // reports under another. With only one keyboard there is nothing to choose
    // between, and rejecting the report would make the keyboard appear dead.
    const ProfiledInterface interface{kNkroKeyboardDescriptor};
    const HidInterfaceProfile& profile = interface.profile();

    const KeyboardProfile* declared = profile.keyboardForReport(3);
    const KeyboardProfile* unexpected = profile.keyboardForReport(200);

    REQUIRE(declared != nullptr);
    CHECK(declared == unexpected);
}

TEST_CASE("an interface with no keyboard reports none") {
    const ProfiledInterface interface{kBootMouseDescriptor};

    CHECK(interface.profile().keyboardForReport(0) == nullptr);
}

TEST_CASE("a builder is reusable across interfaces") {
    ReportDescriptorParser parser;
    InterfaceProfileBuilder builder;

    builder.build(parser, kCompositeKeyboardAndMouseDescriptor.span());
    REQUIRE(builder.profile().mouse.isPresent);
    REQUIRE(builder.profile().usesReportIds);

    builder.build(parser, kBootKeyboardDescriptor.span());

    CHECK_FALSE(builder.profile().mouse.isPresent);
    CHECK_FALSE(builder.profile().usesReportIds);
    CHECK(builder.profile().keyboards.size() == 1);
    CHECK(builder.profile().reportRoutings.size() == 1);
}

}  // TEST_SUITE("hid.profile-builder")
