// Covers walking a HID report descriptor.
//
// The descriptors below are the real ones: the boot keyboard and boot mouse
// layouts from the HID specification, a composite device that multiplexes both
// behind report IDs, and an N-key rollover matrix. Testing against synthetic
// item streams would prove the parser self-consistent without proving it can
// read what actually arrives when a keyboard is plugged in.
//
// What matters most here is bit offsets. Getting an item's semantics slightly
// wrong shifts every field after it, and that surfaces not as a parse failure
// but as a mouse that drifts diagonally or a keyboard that reports the wrong
// key — so the offsets are asserted explicitly rather than inferred.

#include <doctest.h>

#include "hidswitch/core/hid/HidUsage.hpp"
#include "hidswitch/core/hid/ReportDescriptorParser.hpp"
#include "hidswitch/core/hid/ReportField.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace {

using namespace hidswitch::core::hid;
using hidswitch::util::Span;

/// Collects everything the parser emits, so a test can inspect the sequence.
class FieldRecorder final : public IReportFieldSink {
public:
    void onInputField(const ReportField& field) override { fields.push_back(field); }

    void onDescriptorComplete() override { ++completionCalls; }

    [[nodiscard]] std::size_t count() const { return fields.size(); }

    std::vector<ReportField> fields;
    int completionCalls = 0;
};

/// Turns a descriptor written as bytes into something the parser accepts.
class Descriptor {
public:
    Descriptor(std::initializer_list<std::uint8_t> bytes) {
        storage_.reserve(bytes.size());
        for (const std::uint8_t value : bytes) {
            storage_.push_back(static_cast<std::byte>(value));
        }
    }

    [[nodiscard]] Span<const std::byte> span() const {
        return Span<const std::byte>(storage_.data(), storage_.size());
    }

private:
    std::vector<std::byte> storage_;
};

/// The boot keyboard layout from the HID specification. The LED output block
/// sits between the reserved byte and the key array, exactly as it does on real
/// keyboards, which is what makes this descriptor worth using verbatim: output
/// items must not displace the input fields that follow them.
const Descriptor kBootKeyboard{
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x06,        // Usage (Keyboard)
    0xA1, 0x01,        // Collection (Application)
    0x05, 0x07,        //   Usage Page (Keyboard)
    0x19, 0xE0,        //   Usage Minimum (Left Control)
    0x29, 0xE7,        //   Usage Maximum (Right GUI)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, 0x08,        //   Report Count (8)
    0x81, 0x02,        //   Input (Data, Variable, Absolute)  -- modifier byte
    0x95, 0x01,        //   Report Count (1)
    0x75, 0x08,        //   Report Size (8)
    0x81, 0x03,        //   Input (Constant)                  -- reserved byte
    0x95, 0x05,        //   Report Count (5)
    0x75, 0x01,        //   Report Size (1)
    0x05, 0x08,        //   Usage Page (LED)
    0x19, 0x01,        //   Usage Minimum (Num Lock)
    0x29, 0x05,        //   Usage Maximum (Kana)
    0x91, 0x02,        //   Output (Data, Variable, Absolute)
    0x95, 0x01,        //   Report Count (1)
    0x75, 0x03,        //   Report Size (3)
    0x91, 0x03,        //   Output (Constant)
    0x95, 0x06,        //   Report Count (6)
    0x75, 0x08,        //   Report Size (8)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x65,        //   Logical Maximum (101)
    0x05, 0x07,        //   Usage Page (Keyboard)
    0x19, 0x00,        //   Usage Minimum (0)
    0x29, 0x65,        //   Usage Maximum (101)
    0x81, 0x00,        //   Input (Data, Array)               -- six keycodes
    0xC0               // End Collection
};

/// The boot mouse layout: three buttons, five bits of padding, then relative X
/// and Y. The pointer sits in a physical collection nested inside the
/// application collection.
const Descriptor kBootMouse{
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
    0x15, 0x81,        //     Logical Minimum (-127)
    0x25, 0x7F,        //     Logical Maximum (127)
    0x75, 0x08,        //     Report Size (8)
    0x95, 0x02,        //     Report Count (2)
    0x81, 0x06,        //     Input (Data, Variable, Relative)
    0xC0,              //   End Collection
    0xC0               // End Collection
};

/// A composite device: a keyboard under report ID 1 and a mouse under report
/// ID 2, which is how nearly every wireless receiver and gaming keyboard
/// presents itself.
const Descriptor kCompositeKeyboardAndMouse{
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x06,        // Usage (Keyboard)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x01,        //   Report ID (1)
    0x05, 0x07,        //   Usage Page (Keyboard)
    0x19, 0xE0,        //   Usage Minimum (Left Control)
    0x29, 0xE7,        //   Usage Maximum (Right GUI)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, 0x08,        //   Report Count (8)
    0x81, 0x02,        //   Input (Data, Variable, Absolute)
    0xC0,              // End Collection

    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x02,        // Usage (Mouse)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x02,        //   Report ID (2)
    0x09, 0x01,        //   Usage (Pointer)
    0xA1, 0x00,        //   Collection (Physical)
    0x05, 0x09,        //     Usage Page (Button)
    0x19, 0x01,        //     Usage Minimum (Button 1)
    0x29, 0x05,        //     Usage Maximum (Button 5)
    0x15, 0x00,        //     Logical Minimum (0)
    0x25, 0x01,        //     Logical Maximum (1)
    0x95, 0x05,        //     Report Count (5)
    0x75, 0x01,        //     Report Size (1)
    0x81, 0x02,        //     Input (Data, Variable, Absolute)
    0x95, 0x01,        //     Report Count (1)
    0x75, 0x03,        //     Report Size (3)
    0x81, 0x03,        //     Input (Constant)
    0x05, 0x01,        //     Usage Page (Generic Desktop)
    0x09, 0x30,        //     Usage (X)
    0x09, 0x31,        //     Usage (Y)
    0x16, 0x01, 0x80,  //     Logical Minimum (-32767)
    0x26, 0xFF, 0x7F,  //     Logical Maximum (32767)
    0x75, 0x10,        //     Report Size (16)
    0x95, 0x02,        //     Report Count (2)
    0x81, 0x06,        //     Input (Data, Variable, Relative)
    0xC0,              //   End Collection
    0xC0               // End Collection
};

/// An N-key rollover keyboard: a modifier byte followed by a bitmap with one
/// bit per key, so that any number of keys can be reported at once.
const Descriptor kNkroKeyboard{
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x06,        // Usage (Keyboard)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x03,        //   Report ID (3)
    0x05, 0x07,        //   Usage Page (Keyboard)
    0x19, 0xE0,        //   Usage Minimum (Left Control)
    0x29, 0xE7,        //   Usage Maximum (Right GUI)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, 0x08,        //   Report Count (8)
    0x81, 0x02,        //   Input (Data, Variable, Absolute)
    0x19, 0x00,        //   Usage Minimum (0)
    0x29, 0xEF,        //   Usage Maximum (239)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, 0xF0,        //   Report Count (240)
    0x81, 0x02,        //   Input (Data, Variable, Absolute)
    0xC0               // End Collection
};

}  // namespace

TEST_SUITE("hid.descriptor-parser") {

TEST_CASE("the boot keyboard descriptor yields its eight input fields") {
    ReportDescriptorParser parser;
    FieldRecorder recorder;

    const auto summary = parser.parse(kBootKeyboard.span(), recorder);

    CHECK_FALSE(summary.truncated);
    CHECK_FALSE(summary.usesReportIds);
    REQUIRE(recorder.count() == 8);
    CHECK(recorder.completionCalls == 1);
}

TEST_CASE("the keyboard modifier byte collapses into one field") {
    // Eight one-bit variables with a usage range and no individual usages are a
    // bitmap. Emitting eight separate fields would describe one conceptual
    // value eight times, and lose the range that identifies it as the modifiers.
    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(kBootKeyboard.span(), recorder);

    const ReportField& modifiers = recorder.fields[0];

    CHECK(modifiers.bitOffset == 0);
    CHECK(modifiers.bitCount == 8);
    CHECK(modifiers.usagePage == toValue(UsagePage::Keyboard));
    CHECK(modifiers.usageMinimum == toValue(KeyboardUsage::LeftControl));
    CHECK(modifiers.usageMaximum == toValue(KeyboardUsage::RightGui));
    CHECK(modifiers.isVariable);
    CHECK_FALSE(modifiers.isConstant);
    CHECK(modifiers.usageRangeCovers(toValue(KeyboardUsage::LeftControl)));
}

TEST_CASE("the reserved byte is reported as padding rather than dropped") {
    // Padding occupies bits. Discarding it here would leave every later field
    // eight bits too early.
    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(kBootKeyboard.span(), recorder);

    const ReportField& reserved = recorder.fields[1];

    CHECK(reserved.bitOffset == 8);
    CHECK(reserved.bitCount == 8);
    CHECK(reserved.isConstant);
}

TEST_CASE("output items do not displace the input fields that follow") {
    // The LED block sits between the reserved byte and the key array. Output
    // reports have a bit stream of their own, so the keycodes still begin at
    // bit 16 — not at bit 24, as they would if the eight output bits counted.
    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(kBootKeyboard.span(), recorder);

    const ReportField& firstKey = recorder.fields[2];

    CHECK(firstKey.bitOffset == 16);
    CHECK(firstKey.bitCount == 8);
    CHECK_FALSE(firstKey.isVariable);
}

TEST_CASE("the keyboard key array yields one field per keycode slot") {
    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(kBootKeyboard.span(), recorder);

    for (std::size_t slot = 0; slot < 6; ++slot) {
        const ReportField& key = recorder.fields[2 + slot];

        CHECK(key.bitOffset == 16 + 8 * slot);
        CHECK(key.bitCount == 8);
        CHECK_FALSE(key.isVariable);
        CHECK(key.usageMinimum == 0);
        CHECK(key.usageMaximum == 101);
        CHECK(key.applicationUsage == toValue(DesktopUsage::Keyboard));
    }
}

TEST_CASE("the boot mouse descriptor places buttons, padding and axes") {
    ReportDescriptorParser parser;
    FieldRecorder recorder;

    const auto summary = parser.parse(kBootMouse.span(), recorder);

    CHECK_FALSE(summary.truncated);
    REQUIRE(recorder.count() == 4);

    SUBCASE("three buttons collapse into one three-bit field") {
        const ReportField& buttons = recorder.fields[0];
        CHECK(buttons.bitOffset == 0);
        CHECK(buttons.bitCount == 3);
        CHECK(buttons.usagePage == toValue(UsagePage::Button));
        CHECK(buttons.usageMinimum == 1);
        CHECK(buttons.usageMaximum == 3);
        CHECK(buttons.isVariable);
    }

    SUBCASE("five bits of padding follow them") {
        const ReportField& padding = recorder.fields[1];
        CHECK(padding.bitOffset == 3);
        CHECK(padding.bitCount == 5);
        CHECK(padding.isConstant);
    }

    SUBCASE("X and Y are byte aligned and relative") {
        const ReportField& x = recorder.fields[2];
        const ReportField& y = recorder.fields[3];

        CHECK(x.bitOffset == 8);
        CHECK(x.usage == toValue(DesktopUsage::X));
        CHECK(x.isRelative);
        CHECK(y.bitOffset == 16);
        CHECK(y.usage == toValue(DesktopUsage::Y));
        CHECK(y.isRelative);
    }
}

TEST_CASE("a negative logical minimum is sign-extended from its item width") {
    // Written as the single byte 0x81. Reading it as unsigned would give 129
    // and make every mouse delta look positive.
    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(kBootMouse.span(), recorder);

    const ReportField& x = recorder.fields[2];

    CHECK(x.logicalMinimum == -127);
    CHECK(x.logicalMaximum == 127);
    CHECK(x.isSigned());
}

TEST_CASE("a nested physical collection does not replace the application usage") {
    // The pointer's physical collection sits inside the mouse's application
    // collection. Only the outer one identifies the device.
    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(kBootMouse.span(), recorder);

    for (const ReportField& field : recorder.fields) {
        CHECK(field.applicationUsage == toValue(DesktopUsage::Mouse));
        CHECK(field.applicationUsagePage == toValue(UsagePage::GenericDesktop));
    }
}

TEST_CASE("each report ID numbers its bits from zero") {
    // The single most consequential thing to get right about report IDs: two
    // reports share a descriptor but not a bit stream.
    ReportDescriptorParser parser;
    FieldRecorder recorder;

    const auto summary = parser.parse(kCompositeKeyboardAndMouse.span(), recorder);

    CHECK(summary.usesReportIds);
    REQUIRE(recorder.count() == 5);

    const ReportField& keyboardModifiers = recorder.fields[0];
    CHECK(keyboardModifiers.reportId == 1);
    CHECK(keyboardModifiers.bitOffset == 0);

    const ReportField& mouseButtons = recorder.fields[1];
    CHECK(mouseButtons.reportId == 2);
    CHECK(mouseButtons.bitOffset == 0);
    CHECK(mouseButtons.bitCount == 5);
}

TEST_CASE("a composite device keeps its two collections apart") {
    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(kCompositeKeyboardAndMouse.span(), recorder);

    CHECK(recorder.fields[0].applicationUsage == toValue(DesktopUsage::Keyboard));
    CHECK(recorder.fields[1].applicationUsage == toValue(DesktopUsage::Mouse));
    CHECK(recorder.fields[4].applicationUsage == toValue(DesktopUsage::Mouse));
}

TEST_CASE("sixteen-bit axes are placed and signed correctly") {
    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(kCompositeKeyboardAndMouse.span(), recorder);

    const ReportField& x = recorder.fields[3];
    const ReportField& y = recorder.fields[4];

    CHECK(x.bitOffset == 8);
    CHECK(x.bitCount == 16);
    CHECK(x.logicalMinimum == -32767);
    CHECK(x.logicalMaximum == 32767);
    CHECK(y.bitOffset == 24);
    CHECK(y.bitCount == 16);
}

TEST_CASE("an N-key rollover matrix collapses into one wide field") {
    // Two hundred and forty one-bit variables describing one bitmap. Emitting
    // them individually would produce 240 fields and lose the usage range that
    // maps bit position to keycode.
    ReportDescriptorParser parser;
    FieldRecorder recorder;

    parser.parse(kNkroKeyboard.span(), recorder);

    REQUIRE(recorder.count() == 2);

    const ReportField& matrix = recorder.fields[1];

    CHECK(matrix.reportId == 3);
    CHECK(matrix.bitOffset == 8);
    CHECK(matrix.bitCount == 240);
    CHECK(matrix.isVariable);
    CHECK(matrix.usageMinimum == 0);
    CHECK(matrix.usageMaximum == 239);
}

TEST_CASE("local items do not leak past the main item they precede") {
    // Required by the specification. Without it, a usage declared for one field
    // silently names the next one too.
    const Descriptor descriptor{
        0x05, 0x01,        // Usage Page (Generic Desktop)
        0x09, 0x02,        // Usage (Mouse)
        0xA1, 0x01,        // Collection (Application)
        0x09, 0x30,        //   Usage (X)
        0x75, 0x08,        //   Report Size (8)
        0x95, 0x01,        //   Report Count (1)
        0x81, 0x02,        //   Input (Data, Variable, Absolute)
        0x81, 0x02,        //   Input again, with no usage of its own
        0xC0               // End Collection
    };

    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(descriptor.span(), recorder);

    REQUIRE(recorder.count() == 2);
    CHECK(recorder.fields[0].usage == toValue(DesktopUsage::X));
    CHECK(recorder.fields[1].usage == 0);
}

TEST_CASE("the last usage applies to any elements the descriptor did not name") {
    // A report count larger than the number of usages listed. The specification
    // says the final usage repeats.
    const Descriptor descriptor{
        0x05, 0x01,        // Usage Page (Generic Desktop)
        0x09, 0x02,        // Usage (Mouse)
        0xA1, 0x01,        // Collection (Application)
        0x09, 0x30,        //   Usage (X)
        0x09, 0x31,        //   Usage (Y)
        0x75, 0x08,        //   Report Size (8)
        0x95, 0x04,        //   Report Count (4)
        0x81, 0x02,        //   Input (Data, Variable, Absolute)
        0xC0               // End Collection
    };

    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(descriptor.span(), recorder);

    REQUIRE(recorder.count() == 4);
    CHECK(recorder.fields[0].usage == toValue(DesktopUsage::X));
    CHECK(recorder.fields[1].usage == toValue(DesktopUsage::Y));
    CHECK(recorder.fields[2].usage == toValue(DesktopUsage::Y));
    CHECK(recorder.fields[3].usage == toValue(DesktopUsage::Y));
}

TEST_CASE("a four-byte usage carries its own page") {
    // Horizontal scrolling lives on the consumer page but is reported by mice,
    // so mouse descriptors reach for it with an extended usage rather than
    // switching pages.
    const Descriptor descriptor{
        0x05, 0x01,                    // Usage Page (Generic Desktop)
        0x09, 0x02,                    // Usage (Mouse)
        0xA1, 0x01,                    // Collection (Application)
        0x0B, 0x38, 0x02, 0x0C, 0x00,  //   Usage (Consumer page, AC Pan)
        0x75, 0x08,                    //   Report Size (8)
        0x95, 0x01,                    //   Report Count (1)
        0x81, 0x06,                    //   Input (Data, Variable, Relative)
        0xC0                           // End Collection
    };

    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(descriptor.span(), recorder);

    REQUIRE(recorder.count() == 1);
    CHECK(recorder.fields[0].usagePage == toValue(UsagePage::Consumer));
    CHECK(recorder.fields[0].usage == toValue(ConsumerUsage::AcPan));
}

TEST_CASE("push and pop restore the global state around them") {
    const Descriptor descriptor{
        0x05, 0x01,        // Usage Page (Generic Desktop)
        0x09, 0x02,        // Usage (Mouse)
        0xA1, 0x01,        // Collection (Application)
        0x75, 0x08,        //   Report Size (8)
        0x95, 0x01,        //   Report Count (1)
        0xA4,              //   Push
        0x75, 0x10,        //     Report Size (16)
        0x09, 0x30,        //     Usage (X)
        0x81, 0x02,        //     Input -- sixteen bits wide
        0xB4,              //   Pop
        0x09, 0x31,        //   Usage (Y)
        0x81, 0x02,        //   Input -- back to eight bits
        0xC0               // End Collection
    };

    ReportDescriptorParser parser;
    FieldRecorder recorder;
    const auto summary = parser.parse(descriptor.span(), recorder);

    CHECK_FALSE(summary.truncated);
    REQUIRE(recorder.count() == 2);
    CHECK(recorder.fields[0].bitCount == 16);
    CHECK(recorder.fields[1].bitCount == 8);
    CHECK(recorder.fields[1].bitOffset == 16);
}

TEST_CASE("a descriptor ending inside an item is reported as truncated") {
    // The fields found before the break are still valid and still delivered;
    // what would have followed them is not trustworthy.
    const Descriptor descriptor{
        0x05, 0x01,        // Usage Page (Generic Desktop)
        0x09, 0x02,        // Usage (Mouse)
        0xA1, 0x01,        // Collection (Application)
        0x75, 0x08,        //   Report Size (8)
        0x95, 0x01,        //   Report Count (1)
        0x09, 0x30,        //   Usage (X)
        0x81, 0x02,        //   Input
        0x75               //   Report Size, with its data byte missing
    };

    ReportDescriptorParser parser;
    FieldRecorder recorder;
    const auto summary = parser.parse(descriptor.span(), recorder);

    CHECK(summary.truncated);
    CHECK(recorder.count() == 1);
    CHECK(recorder.completionCalls == 1);
}

TEST_CASE("an empty descriptor yields nothing and is not an error") {
    ReportDescriptorParser parser;
    FieldRecorder recorder;

    const auto summary = parser.parse(Span<const std::byte>(), recorder);

    CHECK_FALSE(summary.truncated);
    CHECK(summary.emittedFieldCount == 0);
    CHECK(recorder.count() == 0);
    CHECK(recorder.completionCalls == 1);
}

TEST_CASE("a long item is stepped over without disturbing what follows") {
    // Long items carry nothing this firmware acts on, but skipping them by the
    // wrong number of bytes desynchronises the whole item stream.
    const Descriptor descriptor{
        0x05, 0x01,                    // Usage Page (Generic Desktop)
        0x09, 0x02,                    // Usage (Mouse)
        0xA1, 0x01,                    // Collection (Application)
        0xFE, 0x02, 0x0F, 0xAA, 0xBB,  //   Long item, two data bytes
        0x09, 0x30,                    //   Usage (X)
        0x75, 0x08,                    //   Report Size (8)
        0x95, 0x01,                    //   Report Count (1)
        0x81, 0x02,                    //   Input
        0xC0                           // End Collection
    };

    ReportDescriptorParser parser;
    FieldRecorder recorder;
    const auto summary = parser.parse(descriptor.span(), recorder);

    CHECK_FALSE(summary.truncated);
    REQUIRE(recorder.count() == 1);
    CHECK(recorder.fields[0].usage == toValue(DesktopUsage::X));
    CHECK(recorder.fields[0].bitCount == 8);
}

TEST_CASE("an item with a zero report size or count emits nothing") {
    const Descriptor descriptor{
        0x05, 0x01,        // Usage Page (Generic Desktop)
        0x09, 0x02,        // Usage (Mouse)
        0xA1, 0x01,        // Collection (Application)
        0x81, 0x02,        //   Input, with no size or count ever declared
        0xC0               // End Collection
    };

    ReportDescriptorParser parser;
    FieldRecorder recorder;
    parser.parse(descriptor.span(), recorder);

    CHECK(recorder.count() == 0);
}

TEST_CASE("a parser is reusable across descriptors") {
    // One parser serves every interface of every device plugged in, so nothing
    // may survive from one walk into the next.
    ReportDescriptorParser parser;

    FieldRecorder first;
    parser.parse(kCompositeKeyboardAndMouse.span(), first);
    REQUIRE(first.count() == 5);

    FieldRecorder second;
    const auto summary = parser.parse(kBootMouse.span(), second);

    CHECK(second.count() == 4);
    CHECK_FALSE(summary.usesReportIds);
    CHECK(second.fields[0].reportId == 0);
    CHECK(second.fields[0].bitOffset == 0);
}

}  // TEST_SUITE("hid.descriptor-parser")
