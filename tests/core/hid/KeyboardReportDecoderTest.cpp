// Covers reading a keyboard report, and choosing how to read it.
//
// Keyboards disagree about how to report keys more than any other device class
// here, and the disagreement is not always visible from the descriptor: dongles
// declare an N-key rollover collection and then send boot-style reports,
// keyboards declare report IDs and then omit them. The fallback chain exists
// for those cases, so most of these tests are about what happens when the
// descriptor and the report do not match.

#include <doctest.h>

#include "SampleDescriptors.hpp"

#include "hidswitch/core/hid/HidInterfaceProfile.hpp"
#include "hidswitch/core/hid/InterfaceProfileBuilder.hpp"
#include "hidswitch/core/hid/KeyboardReportDecoder.hpp"
#include "hidswitch/core/hid/ReportDescriptorParser.hpp"
#include "hidswitch/core/input/KeyboardReport.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace {

using namespace hidswitch::core::hid;
using namespace hidswitch::core::input;
using namespace hidswitch::testing;
using hidswitch::util::Span;

/// Keycodes used below, from the keyboard usage page.
constexpr std::uint8_t kKeyA = 0x04;
constexpr std::uint8_t kKeyB = 0x05;
constexpr std::uint8_t kKeyC = 0x06;

class RawReport {
public:
    RawReport(std::initializer_list<std::uint8_t> values) {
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

/// A descriptor turned into a profile, as the USB host layer does on connect.
class ProfiledKeyboard {
public:
    template <std::size_t Length>
    explicit ProfiledKeyboard(const DescriptorBytes<Length>& descriptor) {
        builder_.build(parser_, descriptor.span());
    }

    [[nodiscard]] const HidInterfaceProfile& profile() const { return builder_.profile(); }

private:
    ReportDescriptorParser parser_;
    InterfaceProfileBuilder builder_;
};

}  // namespace

TEST_SUITE("hid.keyboard-decoder") {

TEST_CASE("a keyboard report is the wire format it travels in") {
    // The same representation serves the decoder, the serial link and the USB
    // device, so nothing is ever converted between them.
    KeyboardReport report;
    report.setModifiers(KeyboardModifier::LeftShift | KeyboardModifier::RightControl);
    report.addKeycode(kKeyA);

    const auto bytes = report.toWireBytes();

    CHECK(bytes.size() == 8);
    CHECK(static_cast<unsigned>(bytes[0]) == 0x12);
    CHECK(static_cast<unsigned>(bytes[1]) == 0x00);
    CHECK(static_cast<unsigned>(bytes[2]) == kKeyA);

    CHECK(KeyboardReport::fromWireBytes(Span<const std::byte>(bytes)) == report);
}

TEST_CASE("a short payload becomes an empty report") {
    // Releasing every key is the safe reading of a payload that is not a
    // report: a stuck key is worse than a dropped one.
    const RawReport truncated{0x02, 0x00, kKeyA};

    CHECK(KeyboardReport::fromWireBytes(truncated.span()).isEmpty());
}

TEST_CASE("adding the same key twice takes only one slot") {
    // Two keyboards reporting the same key held must not consume two of the six
    // slots for it.
    KeyboardReport report;

    CHECK(report.addKeycode(kKeyA));
    CHECK_FALSE(report.addKeycode(kKeyA));
    CHECK(report.keycodeCount() == 1);
}

TEST_CASE("a zero keycode is not a key") {
    KeyboardReport report;

    CHECK_FALSE(report.addKeycode(0));
    CHECK(report.isEmpty());
}

TEST_CASE("a report fills only as many slots as the format has") {
    KeyboardReport report;

    for (std::uint8_t keycode = 0x04; keycode < 0x0A; ++keycode) {
        CHECK(report.addKeycode(keycode));
    }

    CHECK(report.keycodeCount() == 6);
    CHECK_FALSE(report.addKeycode(0x0A));
}

TEST_CASE("a boot-protocol report decodes to its modifiers and keys") {
    const ProfiledKeyboard keyboard{kBootKeyboardDescriptor};
    const RawReport raw{0x03, 0x00, kKeyA, kKeyB, 0x00, 0x00, 0x00, 0x00};
    KeyboardReport decoded;

    const auto outcome = KeyboardReportRouter{}.decode(raw.span(), keyboard.profile(), true, decoded);

    CHECK(outcome.decoded);
    CHECK(outcome.strategy == KeyboardReportRouter::Strategy::BootProtocol);
    CHECK(decoded.modifiers().containsAll(KeyboardModifier::LeftControl |
                                          KeyboardModifier::LeftShift));
    CHECK(decoded.containsKeycode(kKeyA));
    CHECK(decoded.containsKeycode(kKeyB));
    CHECK(decoded.keycodeCount() == 2);
}

TEST_CASE("an interface in boot protocol ignores what its descriptor said") {
    // The interface was switched to boot mode after enumeration, so the layout
    // is fixed by the specification and the descriptor is no longer describing
    // what arrives.
    const ProfiledKeyboard keyboard{kNkroKeyboardDescriptor};
    const RawReport raw{0x00, 0x00, kKeyC, 0x00, 0x00, 0x00, 0x00, 0x00};
    KeyboardReport decoded;

    const auto outcome = KeyboardReportRouter{}.decode(raw.span(), keyboard.profile(), true, decoded);

    CHECK(outcome.strategy == KeyboardReportRouter::Strategy::BootProtocol);
    CHECK(decoded.containsKeycode(kKeyC));
}

TEST_CASE("an N-key rollover report decodes from its bitmap") {
    const ProfiledKeyboard keyboard{kNkroKeyboardDescriptor};

    // Report ID 3, a modifier byte, then thirty bytes of key bitmap. Bit 4 of
    // the first bitmap byte is usage 0x04.
    std::vector<std::uint8_t> bytes{0x03, 0x02};
    bytes.resize(2 + 30, 0x00);
    bytes[2] = 0b0001'0000;  // usage 4
    bytes[3] = 0b0000'0001;  // usage 8

    std::vector<std::byte> raw;
    raw.reserve(bytes.size());
    for (const std::uint8_t value : bytes) {
        raw.push_back(static_cast<std::byte>(value));
    }

    KeyboardReport decoded;
    const auto outcome = KeyboardReportRouter{}.decode(
        Span<const std::byte>(raw.data(), raw.size()), keyboard.profile(), false, decoded);

    CHECK(outcome.decoded);
    CHECK(outcome.strategy == KeyboardReportRouter::Strategy::KeyMatrix);
    CHECK(decoded.modifiers().containsAll(KeyboardModifier::LeftShift));
    CHECK(decoded.containsKeycode(0x04));
    CHECK(decoded.containsKeycode(0x08));
    CHECK(decoded.keycodeCount() == 2);
}

TEST_CASE("more keys held than a report can carry are truncated") {
    // Which is what an N-key rollover keyboard's own firmware does when asked
    // to speak the boot protocol.
    const ProfiledKeyboard keyboard{kNkroKeyboardDescriptor};

    std::vector<std::byte> raw;
    raw.push_back(std::byte{0x03});
    raw.push_back(std::byte{0x00});
    for (std::size_t index = 0; index < 30; ++index) {
        raw.push_back(std::byte{0xFF});
    }

    KeyboardReport decoded;
    const auto outcome = KeyboardReportRouter{}.decode(
        Span<const std::byte>(raw.data(), raw.size()), keyboard.profile(), false, decoded);

    CHECK(outcome.decoded);
    CHECK(decoded.keycodeCount() == 6);

    // Bit zero of the matrix stands for usage zero, the keyboard page's code
    // for "no key", so the six slots hold usages one through six.
    CHECK_FALSE(decoded.containsKeycode(0));
    CHECK(decoded.containsKeycode(1));
    CHECK(decoded.containsKeycode(6));
}

TEST_CASE("a matrix decoder refuses a layout whose numbers do not add up") {
    // Refusing is what lets the chain fall through. Guessing the mapping from
    // bit position to keycode would produce plausible-looking wrong keys.
    KeyboardProfile keyboard;
    keyboard.usesKeyMatrix = true;
    keyboard.keyMatrix.isPresent = true;
    keyboard.keyMatrix.bitOffset = 8;
    keyboard.keyMatrix.bitCount = 240;
    keyboard.keyMatrixFirstUsage = 0;
    keyboard.keyMatrixLastUsage = 100;  // one hundred and one usages, 240 bits
    keyboard.modifiers.isPresent = true;
    keyboard.modifiers.bitCount = 8;

    const RawReport raw{0x00, 0xFF, 0xFF};
    KeyboardReport decoded;

    CHECK_FALSE(KeyMatrixKeyboardDecoder{}.tryDecode(raw.span(), keyboard, decoded));
    CHECK(decoded.isEmpty());
}

TEST_CASE("a matrix decoder refuses a modifier field of the wrong width") {
    KeyboardProfile keyboard;
    keyboard.usesKeyMatrix = true;
    keyboard.keyMatrix.isPresent = true;
    keyboard.keyMatrix.bitCount = 8;
    keyboard.keyMatrixFirstUsage = 0;
    keyboard.keyMatrixLastUsage = 7;
    keyboard.modifiers.isPresent = true;
    keyboard.modifiers.bitCount = 4;

    const RawReport raw{0xFF, 0xFF};
    KeyboardReport decoded;

    CHECK_FALSE(KeyMatrixKeyboardDecoder{}.tryDecode(raw.span(), keyboard, decoded));
}

TEST_CASE("a dongle that declares a matrix but sends boot reports still works") {
    // The fallback chain earning its keep. The descriptor announces an N-key
    // rollover matrix; the device transmits eight-byte boot reports.
    constexpr auto declaresMatrixWithoutReportIds = descriptorOf(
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
        0x81, 0x02,        //   Input (Data, Variable, Absolute)
        0x19, 0x00,        //   Usage Minimum (0)
        0x29, 0x67,        //   Usage Maximum (103) -- disagrees with the width
        0x75, 0x01,        //   Report Size (1)
        0x95, 0xF0,        //   Report Count (240)
        0x81, 0x02,        //   Input (Data, Variable, Absolute)
        0xC0               // End Collection
    );

    const ProfiledKeyboard keyboard{declaresMatrixWithoutReportIds};
    const RawReport raw{0x00, 0x00, kKeyB, 0x00, 0x00, 0x00, 0x00, 0x00};
    KeyboardReport decoded;

    const auto outcome =
        KeyboardReportRouter{}.decode(raw.span(), keyboard.profile(), false, decoded);

    CHECK(outcome.decoded);
    CHECK(outcome.strategy == KeyboardReportRouter::Strategy::BootProtocol);
    CHECK(decoded.containsKeycode(kKeyB));
}

TEST_CASE("a report ID is stripped before the layout is applied") {
    // Every offset in a profile is relative to the report body, so reading with
    // the ID byte still attached would shift the whole layout by one.
    const ProfiledKeyboard keyboard{kCompositeKeyboardAndMouseDescriptor};
    const RawReport raw{0x01, 0x08, kKeyA, kKeyB, kKeyC, 0x00, 0x00, 0x00, 0x00};
    KeyboardReport decoded;

    const auto outcome =
        KeyboardReportRouter{}.decode(raw.span(), keyboard.profile(), false, decoded);

    CHECK(outcome.decoded);
    CHECK(outcome.strategy == KeyboardReportRouter::Strategy::DescribedLayout);
    CHECK(decoded.modifiers().containsAll(KeyboardModifier::LeftGui));
    CHECK(decoded.containsKeycode(kKeyA));
    CHECK(decoded.containsKeycode(kKeyC));
    CHECK(decoded.keycodeCount() == 3);
}

TEST_CASE("a described layout reads the modifier byte wherever it sits") {
    KeyboardProfile keyboard;
    keyboard.isPresent = true;
    keyboard.modifiers.isPresent = true;
    keyboard.modifiers.bitOffset = 16;
    keyboard.modifiers.bitCount = 8;
    keyboard.keyArrayByteOffsets.pushBack(3);
    keyboard.keyArrayByteOffsets.pushBack(4);

    const RawReport raw{0xAA, 0xBB, 0x40, kKeyA, kKeyC};
    KeyboardReport decoded;

    CHECK(DescribedLayoutKeyboardDecoder{}.tryDecode(raw.span(), keyboard, decoded));
    CHECK(decoded.modifiers().containsAll(KeyboardModifier::RightAlt));
    CHECK(decoded.containsKeycode(kKeyA));
    CHECK(decoded.containsKeycode(kKeyC));
}

TEST_CASE("a report shorter than the descriptor promised keeps what arrived") {
    KeyboardProfile keyboard;
    keyboard.isPresent = true;
    keyboard.modifiers.isPresent = true;
    keyboard.modifiers.bitOffset = 0;
    keyboard.modifiers.bitCount = 8;
    keyboard.keyArrayByteOffsets.pushBack(1);
    keyboard.keyArrayByteOffsets.pushBack(2);
    keyboard.keyArrayByteOffsets.pushBack(9);

    const RawReport raw{0x01, kKeyA, kKeyB};
    KeyboardReport decoded;

    CHECK(DescribedLayoutKeyboardDecoder{}.tryDecode(raw.span(), keyboard, decoded));
    CHECK(decoded.containsKeycode(kKeyA));
    CHECK(decoded.containsKeycode(kKeyB));
    CHECK(decoded.keycodeCount() == 2);
}

TEST_CASE("an empty report decodes to nothing at all") {
    const ProfiledKeyboard keyboard{kBootKeyboardDescriptor};
    KeyboardReport decoded;

    const auto outcome =
        KeyboardReportRouter{}.decode(Span<const std::byte>(), keyboard.profile(), false, decoded);

    CHECK_FALSE(outcome.decoded);
    CHECK(outcome.strategy == KeyboardReportRouter::Strategy::None);
    CHECK(decoded.isEmpty());
}

TEST_CASE("an interface with no keyboard decodes nothing") {
    const ProfiledKeyboard mouseOnly{kBootMouseDescriptor};
    const RawReport raw{0x00, 0x00, kKeyA, 0x00, 0x00, 0x00, 0x00, 0x00};
    KeyboardReport decoded;

    const auto outcome =
        KeyboardReportRouter{}.decode(raw.span(), mouseOnly.profile(), false, decoded);

    CHECK_FALSE(outcome.decoded);
    CHECK(decoded.isEmpty());
}

TEST_CASE("a failed decode leaves nothing behind") {
    // A partial decode must never reach the host; half a report is a stuck key.
    KeyboardProfile keyboard;
    keyboard.usesKeyMatrix = true;
    keyboard.keyMatrix.isPresent = true;
    keyboard.keyMatrix.bitCount = 240;
    keyboard.keyMatrixFirstUsage = 0;
    keyboard.keyMatrixLastUsage = 10;

    KeyboardReport decoded;
    decoded.addKeycode(kKeyA);

    const RawReport raw{0xFF, 0xFF};

    CHECK_FALSE(KeyMatrixKeyboardDecoder{}.tryDecode(raw.span(), keyboard, decoded));
    CHECK(decoded.isEmpty());
}

TEST_CASE("strategies name themselves") {
    CHECK(BootProtocolKeyboardDecoder{}.name() == "boot-protocol");
    CHECK(KeyMatrixKeyboardDecoder{}.name() == "key-matrix");
    CHECK(DescribedLayoutKeyboardDecoder{}.name() == "described-layout");
}

}  // TEST_SUITE("hid.keyboard-decoder")
