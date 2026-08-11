#pragma once

#include "hidswitch/core/hid/ReportField.hpp"
#include "hidswitch/util/StaticVector.hpp"

#include <array>
#include <cstdint>

namespace hidswitch::core::hid {

/// Where one value sits inside a report body, once it has been located.
///
/// This is what survives from a ReportField after the descriptor has been
/// understood: the descriptor said what the value means, and that question is
/// now answered, so only the question of where to find it remains.
struct ReportValueLocation {
    std::uint16_t bitOffset = 0;
    std::uint16_t bitCount = 0;

    /// Whether the value must be sign-extended when read. Mouse deltas are
    /// signed; button bitmaps and absolute coordinates are not.
    bool isSigned = false;

    /// False when the descriptor never defined this value, in which case
    /// reading it would produce whatever happens to sit at offset zero.
    bool isPresent = false;

    [[nodiscard]] constexpr std::uint16_t byteOffset() const noexcept {
        return static_cast<std::uint16_t>(bitOffset / 8U);
    }
};

/// The pointing device found on an interface, if any.
struct MouseProfile {
    ReportValueLocation buttons;
    ReportValueLocation moveX;
    ReportValueLocation moveY;
    ReportValueLocation wheel;

    /// Horizontal scrolling. Declared on the consumer page even though it
    /// arrives in a mouse report, which is why a mouse descriptor changes usage
    /// page partway through.
    ReportValueLocation pan;

    std::uint8_t reportId = 0;
    bool isPresent = false;

    /// True when the device reports a position rather than a movement — a
    /// graphics tablet or a touch screen rather than a mouse.
    bool reportsAbsolutePosition = false;
};

/// A keyboard found on an interface.
///
/// There may be several. A wireless receiver presents every paired keyboard
/// through one USB interface, telling them apart by report ID, and a keyboard
/// with media keys often declares a second keyboard collection of its own.
struct KeyboardProfile {
    /// Which report these locations apply to.
    std::uint8_t reportId = 0;

    /// The eight modifier bits. Recognised by its usage range covering the left
    /// control usage rather than by its position, since not every keyboard puts
    /// it first.
    ReportValueLocation modifiers;

    /// Byte offsets of the slots holding keycodes, for a keyboard that reports
    /// an array of them. A boot keyboard has six such slots.
    static constexpr std::size_t kMaxKeyArraySlots = 32;
    util::StaticVector<std::uint16_t, kMaxKeyArraySlots> keyArrayByteOffsets;

    /// The bitmap of an N-key rollover keyboard: one bit per key, so that any
    /// number of keys can be held at once instead of the six an array allows.
    ReportValueLocation keyMatrix;
    std::uint32_t keyMatrixFirstUsage = 0;
    std::uint32_t keyMatrixLastUsage = 0;
    bool usesKeyMatrix = false;

    bool isPresent = false;
};

/// Media and browser keys. These are reported either as a bitmap of individual
/// controls or as an array of usage codes, and the two need different decoding.
struct ConsumerControlProfile {
    /// Bits this firmware will look at in a bitmap-style report.
    static constexpr std::size_t kMaxBits = 16;

    std::uint8_t reportId = 0;

    /// The usage each bit stands for, indexed by bit position within the report
    /// body. Zero where the descriptor defined no control for that bit.
    std::array<std::uint16_t, kMaxBits> usageByBit{};

    /// True when controls are reported one bit each.
    bool isBitmap = false;

    /// True when controls are reported as usage codes in an array.
    bool isArray = false;

    ReportValueLocation arrayValue;

    bool isPresent = false;
};

/// Power keys: sleep, wake, shut down.
struct SystemControlProfile {
    static constexpr std::size_t kMaxBits = 8;

    std::uint8_t reportId = 0;
    std::array<std::uint16_t, kMaxBits> usageByBit{};
    bool isBitmap = false;
    bool isArray = false;
    ReportValueLocation arrayValue;
    bool isPresent = false;
};

/// What kind of report a given report ID carries.
enum class ReportKind : std::uint8_t {
    Unknown = 0,
    Keyboard,
    Mouse,
    ConsumerControl,
    SystemControl,
};

/// Everything the firmware learned about one HID interface.
///
/// This is the whole result of reading a report descriptor: enough to take the
/// bytes that arrive on the interrupt endpoint and turn them into keystrokes
/// and pointer movement, and nothing else. A device may present several
/// interfaces and each gets its own profile.
class HidInterfaceProfile {
public:
    /// Keyboards distinguishable by report ID on one interface.
    static constexpr std::size_t kMaxKeyboards = 5;

    /// Report IDs routed. Devices number their reports from one and rarely go
    /// far; anything beyond this is ignored rather than displacing a report
    /// that is actually in use.
    static constexpr std::size_t kMaxRoutedReports = 16;

    struct ReportRouting {
        std::uint8_t reportId = 0;
        ReportKind kind = ReportKind::Unknown;
    };

    /// True when reports from this interface are prefixed with a report ID
    /// byte, which every offset here assumes has already been stripped.
    bool usesReportIds = false;

    MouseProfile mouse;
    util::StaticVector<KeyboardProfile, kMaxKeyboards> keyboards;
    ConsumerControlProfile consumerControl;
    SystemControlProfile systemControl;
    util::StaticVector<ReportRouting, kMaxRoutedReports> reportRoutings;

    /// What kind of report `reportId` carries, or Unknown when nothing on this
    /// interface claimed it.
    [[nodiscard]] ReportKind kindOfReport(std::uint8_t reportId) const noexcept;

    /// The keyboard matching `reportId`.
    ///
    /// Falls back to the only keyboard when the interface has exactly one, so
    /// that a device declaring a report ID for its keyboard but sending reports
    /// under a different one still works — which several wireless receivers do.
    /// Returns nullptr when no keyboard was found at all.
    [[nodiscard]] const KeyboardProfile* keyboardForReport(std::uint8_t reportId) const noexcept;

    /// True when the interface produced nothing this firmware can use.
    [[nodiscard]] bool isEmpty() const noexcept;

    void clear() noexcept;
};

}  // namespace hidswitch::core::hid
