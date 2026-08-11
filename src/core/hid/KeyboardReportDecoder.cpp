#include "hidswitch/core/hid/KeyboardReportDecoder.hpp"

#include "hidswitch/core/hid/ReportValueExtractor.hpp"

#include <array>

namespace hidswitch::core::hid {

namespace {

using input::KeyboardReport;

/// Byte positions within a boot-protocol report.
constexpr std::size_t kBootModifierOffset = 0;
constexpr std::size_t kBootFirstKeycodeOffset = 2;

/// The modifier field must be exactly this wide for a key matrix report to be
/// readable; anything else means the descriptor is describing a layout the
/// matrix decoder would misread.
constexpr std::uint16_t kModifierBits = 8;

}  // namespace

bool BootProtocolKeyboardDecoder::tryDecode(util::Span<const std::byte> reportBody,
                                            const KeyboardProfile& /*keyboard*/,
                                            KeyboardReport& destination) const noexcept {
    destination.clear();

    if (reportBody.size() < KeyboardReport::kWireSize) {
        return false;
    }

    const auto modifierBits = static_cast<std::uint8_t>(reportBody[kBootModifierOffset]);
    destination.setModifiers(input::KeyboardModifiers::fromRaw(modifierBits));

    // Byte 1 is reserved and skipped. Empty slots hold zero, which addKeycode
    // rejects, so a partly filled report needs no special handling.
    for (std::size_t slot = 0; slot < KeyboardReport::kKeycodeCapacity; ++slot) {
        destination.addKeycode(static_cast<std::uint8_t>(reportBody[kBootFirstKeycodeOffset + slot]));
    }

    return true;
}

bool KeyMatrixKeyboardDecoder::tryDecode(util::Span<const std::byte> reportBody,
                                         const KeyboardProfile& keyboard,
                                         KeyboardReport& destination) const noexcept {
    destination.clear();

    if (!keyboard.usesKeyMatrix || !keyboard.keyMatrix.isPresent) {
        return false;
    }

    // The bitmap is only decodable if every bit corresponds to exactly one
    // usage. When the declared range and the declared width disagree, the
    // mapping from bit position to keycode is unknown, and guessing it would
    // produce plausible-looking wrong keys.
    const std::uint32_t usagesInRange = keyboard.keyMatrixLastUsage - keyboard.keyMatrixFirstUsage + 1U;

    if (keyboard.keyMatrixLastUsage < keyboard.keyMatrixFirstUsage ||
        usagesInRange != keyboard.keyMatrix.bitCount) {
        return false;
    }

    // A modifier field of any other width means this is not the layout the
    // matrix decoder expects. Refusing lets the fallback chain try a decoder
    // that can cope, which is what the dongles declaring an unused matrix need.
    if (!keyboard.modifiers.isPresent || keyboard.modifiers.bitCount != kModifierBits) {
        return false;
    }

    const auto modifierBits =
        static_cast<std::uint8_t>(readUnsignedValue(reportBody, keyboard.modifiers));
    destination.setModifiers(input::KeyboardModifiers::fromRaw(modifierBits));

    std::array<std::uint8_t, KeyboardReport::kKeycodeCapacity> keycodes{};
    const std::size_t found = collectSetUsages(reportBody, keyboard.keyMatrix,
                                               keyboard.keyMatrixFirstUsage,
                                               util::Span<std::uint8_t>(keycodes));

    for (std::size_t index = 0; index < found; ++index) {
        destination.addKeycode(keycodes[index]);
    }

    return true;
}

bool DescribedLayoutKeyboardDecoder::tryDecode(util::Span<const std::byte> reportBody,
                                               const KeyboardProfile& keyboard,
                                               KeyboardReport& destination) const noexcept {
    destination.clear();

    const bool hasAnythingToRead =
        keyboard.modifiers.isPresent || !keyboard.keyArrayByteOffsets.empty();

    if (!hasAnythingToRead) {
        return false;
    }

    if (keyboard.modifiers.isPresent) {
        // The modifier byte does not have to sit first, and on keyboards that
        // prefix their report with other data it does not.
        if (keyboard.modifiers.byteOffset() >= reportBody.size()) {
            return false;
        }

        const auto modifierBits =
            static_cast<std::uint8_t>(readUnsignedValue(reportBody, keyboard.modifiers));
        destination.setModifiers(input::KeyboardModifiers::fromRaw(modifierBits));
    }

    for (const std::uint16_t byteOffset : keyboard.keyArrayByteOffsets) {
        if (byteOffset >= reportBody.size()) {
            // The report is shorter than the descriptor promised. The slots
            // that did arrive are still valid.
            break;
        }

        destination.addKeycode(static_cast<std::uint8_t>(reportBody[byteOffset]));
    }

    return true;
}

KeyboardReportRouter::Outcome KeyboardReportRouter::decode(util::Span<const std::byte> rawReport,
                                                           const HidInterfaceProfile& profile,
                                                           bool interfaceUsesBootProtocol,
                                                           KeyboardReport& destination) const noexcept {
    destination.clear();

    if (rawReport.empty()) {
        return Outcome{};
    }

    // An interface switched to the boot protocol reports the fixed layout
    // regardless of what its descriptor said, and boot reports carry no report
    // ID.
    if (interfaceUsesBootProtocol) {
        const KeyboardProfile fallback;
        const bool decoded = bootProtocolDecoder_.tryDecode(rawReport, fallback, destination);
        return Outcome{decoded, decoded ? Strategy::BootProtocol : Strategy::None};
    }

    const std::uint8_t reportId =
        profile.usesReportIds ? static_cast<std::uint8_t>(rawReport[0]) : std::uint8_t{0};

    // Every offset in a profile is relative to the report body, so the report
    // ID byte comes off before anything is read.
    const util::Span<const std::byte> reportBody =
        profile.usesReportIds ? rawReport.subspan(1) : rawReport;

    const KeyboardProfile* keyboard = profile.keyboardForReport(reportId);

    if (keyboard == nullptr) {
        return Outcome{};
    }

    if (keyboard->usesKeyMatrix &&
        keyMatrixDecoder_.tryDecode(reportBody, *keyboard, destination)) {
        return Outcome{true, Strategy::KeyMatrix};
    }

    // A report of exactly the boot-protocol length, from an interface that uses
    // no report IDs, is almost certainly a boot-protocol report whatever its
    // descriptor claimed — and reading it as one costs nothing if the
    // descriptor happened to describe the same thing.
    if (!profile.usesReportIds && reportBody.size() == KeyboardReport::kWireSize &&
        bootProtocolDecoder_.tryDecode(reportBody, *keyboard, destination)) {
        return Outcome{true, Strategy::BootProtocol};
    }

    if (describedLayoutDecoder_.tryDecode(reportBody, *keyboard, destination)) {
        return Outcome{true, Strategy::DescribedLayout};
    }

    return Outcome{};
}

}  // namespace hidswitch::core::hid
