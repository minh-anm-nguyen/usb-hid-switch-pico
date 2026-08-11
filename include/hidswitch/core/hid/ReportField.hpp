#pragma once

#include "hidswitch/core/hid/HidUsage.hpp"

#include <cstdint>

namespace hidswitch::core::hid {

/// One value inside a HID input report: where it sits, and what it means.
///
/// This is what a report descriptor ultimately describes — a descriptor is a
/// program whose output is a list of these. Separating the two lets the parser
/// worry only about walking the item stream correctly, and lets everything
/// downstream reason about a flat sequence of located values rather than about
/// nested collections, inherited global state and repeated usages.
struct ReportField {
    /// Which report this field belongs to. Zero when the device uses no report
    /// IDs, in which case there is only one report.
    std::uint8_t reportId = 0;

    /// Bit position within the report body. The report ID byte, when there is
    /// one, is not counted: it is stripped before decoding, so every offset
    /// here is relative to what remains.
    std::uint16_t bitOffset = 0;

    /// Width of the field in bits.
    std::uint16_t bitCount = 0;

    /// Vocabulary this field's usage is drawn from.
    std::uint16_t usagePage = 0;

    /// What the field means within its page. Zero when the descriptor gave the
    /// field no usage of its own, which is normal for padding and for the
    /// elements of a usage range.
    std::uint16_t usage = 0;

    /// The usage of the enclosing application collection, and its page. This is
    /// what distinguishes a button on a mouse from a button on a keyboard's
    /// integrated pointing stick: the fields look identical, and only the
    /// collection they sit in says which device they belong to.
    std::uint16_t applicationUsage = 0;
    std::uint16_t applicationUsagePage = 0;

    /// The inclusive range of usages assigned to this field, when the
    /// descriptor gave one. A modifier byte and an N-key rollover bitmap are
    /// both recognised by their range rather than by individual usages.
    std::uint32_t usageMinimum = 0;
    std::uint32_t usageMaximum = 0;

    /// The range of values the field can hold. The minimum being negative is
    /// what says a value must be sign-extended when it is pulled out.
    std::int32_t logicalMinimum = 0;
    std::int32_t logicalMaximum = 0;

    /// Padding rather than data. Reported instead of dropped because padding
    /// occupies bits, and the fields after it are only correctly placed if
    /// those bits are accounted for.
    bool isConstant = false;

    /// Each bit or element stands on its own, as against an array of usage
    /// codes. A keyboard's six-key rollover is an array; its modifier byte is
    /// variable; and the two need entirely different decoding.
    bool isVariable = false;

    /// Reports a change since the last report rather than an absolute value.
    /// True for mouse movement, false for an absolute pointer.
    bool isRelative = false;

    /// Byte position of the field's first bit within the report body.
    [[nodiscard]] constexpr std::uint16_t byteOffset() const noexcept {
        return static_cast<std::uint16_t>(bitOffset / 8U);
    }

    /// Bit position within that first byte.
    [[nodiscard]] constexpr std::uint8_t bitOffsetWithinByte() const noexcept {
        return static_cast<std::uint8_t>(bitOffset % 8U);
    }

    /// True when the descriptor assigned this field a contiguous usage range.
    [[nodiscard]] constexpr bool hasUsageRange() const noexcept {
        return usageMaximum >= usageMinimum && usageMaximum != 0;
    }

    /// True when `candidate` falls inside this field's usage range.
    [[nodiscard]] constexpr bool usageRangeCovers(std::uint32_t candidate) const noexcept {
        return hasUsageRange() && candidate >= usageMinimum && candidate <= usageMaximum;
    }

    /// True when values read from this field must be sign-extended.
    [[nodiscard]] constexpr bool isSigned() const noexcept { return logicalMinimum < 0; }
};

/// Receives fields as the parser walks a report descriptor.
///
/// The parser pushes rather than returning a collection, because the number of
/// fields a descriptor produces is not bounded by anything the firmware
/// controls — a keyboard with a full N-key rollover matrix and a dozen
/// collections can run to hundreds. Pushing lets each consumer keep only what
/// it recognises, which is a handful of located values, instead of every
/// consumer having to reserve room for the worst descriptor it might ever meet.
class IReportFieldSink {
public:
    IReportFieldSink() = default;
    IReportFieldSink(const IReportFieldSink&) = delete;
    IReportFieldSink& operator=(const IReportFieldSink&) = delete;

    virtual ~IReportFieldSink() = default;

    /// Called once per input field, in the order the descriptor defines them.
    virtual void onInputField(const ReportField& field) = 0;

    /// Called after the last field, whether or not the descriptor was
    /// well-formed. Implementations use it to finish deductions that need the
    /// whole picture.
    virtual void onDescriptorComplete() {}

protected:
    IReportFieldSink(IReportFieldSink&&) = default;
    IReportFieldSink& operator=(IReportFieldSink&&) = default;
};

}  // namespace hidswitch::core::hid
