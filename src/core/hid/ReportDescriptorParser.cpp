#include "hidswitch/core/hid/ReportDescriptorParser.hpp"

#include <array>
#include <limits>

namespace hidswitch::core::hid {

namespace {

/// Item header layout: the low two bits give the data length, the next two the
/// item type, and the top four the tag.
constexpr std::uint8_t kSizeFieldMask = 0x03;
constexpr std::uint8_t kTypeFieldShift = 2;
constexpr std::uint8_t kTypeFieldMask = 0x03;
constexpr std::uint8_t kTagFieldShift = 4;

/// A header of exactly this value introduces a long item, whose length is
/// carried in the following byte instead of in the header.
constexpr std::uint8_t kLongItemHeader = 0xFE;

/// The two-bit size field encodes zero, one, two or four data bytes. Three
/// bytes is not representable, which is why the last entry is four.
constexpr std::array<std::uint8_t, 4> kItemDataSizes{0, 1, 2, 4};

enum class ItemType : std::uint8_t {
    Main   = 0,
    Global = 1,
    Local  = 2,
    Reserved = 3,
};

enum class MainTag : std::uint8_t {
    Input         = 0x08,
    Output        = 0x09,
    Collection    = 0x0A,
    Feature       = 0x0B,
    EndCollection = 0x0C,
};

enum class GlobalTag : std::uint8_t {
    UsagePage    = 0x00,
    LogicalMin   = 0x01,
    LogicalMax   = 0x02,
    PhysicalMin  = 0x03,
    PhysicalMax  = 0x04,
    UnitExponent = 0x05,
    Unit         = 0x06,
    ReportSize   = 0x07,
    ReportId     = 0x08,
    ReportCount  = 0x09,
    Push         = 0x0A,
    Pop          = 0x0B,
};

enum class LocalTag : std::uint8_t {
    Usage    = 0x00,
    UsageMin = 0x01,
    UsageMax = 0x02,
};

/// Attribute bits carried by an Input main item.
constexpr std::uint32_t kInputConstant = 1U << 0U;
constexpr std::uint32_t kInputVariable = 1U << 1U;
constexpr std::uint32_t kInputRelative = 1U << 2U;

/// A usage written as four bytes carries its page in the upper half, rather
/// than inheriting the current global usage page.
constexpr std::uint32_t kExtendedUsageThreshold = 0x0001'0000U;

/// Reads `size` little-endian bytes as an unsigned value.
[[nodiscard]] std::uint32_t readUnsigned(util::Span<const std::byte> data, std::uint8_t size) noexcept {
    std::uint32_t value = 0;

    for (std::uint8_t index = 0; index < size; ++index) {
        value |= static_cast<std::uint32_t>(data[index]) << (8U * index);
    }

    return value;
}

/// Reinterprets the same bytes as a signed value, sign-extending from whatever
/// width the item used. Logical minimum and maximum are signed by definition,
/// and a mouse's -127 delta is stored as a single 0x81 byte.
[[nodiscard]] std::int32_t toSigned(std::uint32_t value, std::uint8_t size) noexcept {
    switch (size) {
        case 1:
            return static_cast<std::int8_t>(value & 0xFFU);
        case 2:
            return static_cast<std::int16_t>(value & 0xFFFFU);
        case 4:
            return static_cast<std::int32_t>(value);
        default:
            return 0;
    }
}

}  // namespace

void ReportDescriptorParser::reset() noexcept {
    globals_ = GlobalItemState{};
    globalStack_.clear();
    usages_.clear();
    reportCursors_.clear();

    usageMinimum_ = 0;
    usageMaximum_ = 0;
    applicationUsage_ = 0;
    applicationUsagePage_ = 0;
    collectionDepth_ = 0;
    summary_ = Summary{};
}

void ReportDescriptorParser::clearLocalItems() noexcept {
    // Local items apply to the next main item only. Clearing them afterwards is
    // required by the specification, and forgetting to do it makes a usage
    // declared for one field leak into the next.
    usages_.clear();
    usageMinimum_ = 0;
    usageMaximum_ = 0;
}

ReportDescriptorParser::ReportBitCursor* ReportDescriptorParser::cursorFor(
    std::uint8_t reportId) noexcept {
    for (ReportBitCursor& cursor : reportCursors_) {
        if (cursor.reportId == reportId) {
            return &cursor;
        }
    }

    if (!reportCursors_.pushBack(ReportBitCursor{reportId, 0})) {
        return nullptr;
    }

    return &reportCursors_.back();
}

ReportDescriptorParser::Summary ReportDescriptorParser::parse(util::Span<const std::byte> descriptor,
                                                              IReportFieldSink& sink) noexcept {
    reset();

    std::size_t position = 0;

    while (position < descriptor.size()) {
        const auto header = static_cast<std::uint8_t>(descriptor[position]);

        if (header == kLongItemHeader) {
            // Long items carry no information this firmware acts on, but they
            // must be stepped over exactly or every following item is misread.
            if (position + 3 > descriptor.size()) {
                summary_.truncated = true;
                break;
            }

            const auto longDataSize = static_cast<std::size_t>(descriptor[position + 1]);
            position += 3 + longDataSize;
            ++summary_.itemCount;
            continue;
        }

        const std::uint8_t dataSize = kItemDataSizes[header & kSizeFieldMask];
        const auto itemType = static_cast<ItemType>((header >> kTypeFieldShift) & kTypeFieldMask);
        const auto itemTag = static_cast<std::uint8_t>(header >> kTagFieldShift);

        if (position + 1 + dataSize > descriptor.size()) {
            // The descriptor ends inside an item. Whatever was emitted before
            // this point is still correct; nothing after it can be trusted.
            summary_.truncated = true;
            break;
        }

        const std::uint32_t unsignedValue =
            readUnsigned(descriptor.subspan(position + 1, dataSize), dataSize);

        position += 1U + dataSize;
        ++summary_.itemCount;

        switch (itemType) {
            case ItemType::Main:
                handleMainItem(itemTag, unsignedValue, sink);
                break;

            case ItemType::Global:
                handleGlobalItem(itemTag, unsignedValue, toSigned(unsignedValue, dataSize));
                break;

            case ItemType::Local:
                handleLocalItem(itemTag, unsignedValue, dataSize);
                break;

            case ItemType::Reserved:
                break;
        }
    }

    sink.onDescriptorComplete();
    return summary_;
}

void ReportDescriptorParser::handleGlobalItem(std::uint8_t tag, std::uint32_t unsignedValue,
                                              std::int32_t signedValue) noexcept {
    switch (static_cast<GlobalTag>(tag)) {
        case GlobalTag::UsagePage:
            globals_.usagePage = static_cast<std::uint16_t>(unsignedValue);
            break;

        case GlobalTag::LogicalMin:
            globals_.logicalMinimum = signedValue;
            break;

        case GlobalTag::LogicalMax:
            globals_.logicalMaximum = signedValue;
            break;

        case GlobalTag::ReportSize:
            globals_.reportSize = static_cast<std::uint16_t>(unsignedValue);
            break;

        case GlobalTag::ReportCount:
            globals_.reportCount = static_cast<std::uint16_t>(unsignedValue);
            break;

        case GlobalTag::ReportId:
            globals_.reportId = static_cast<std::uint8_t>(unsignedValue);

            // A report ID anywhere in the descriptor means every report from
            // this interface is prefixed with one, including reports defined
            // before the ID was declared.
            summary_.usesReportIds = true;
            break;

        case GlobalTag::Push:
            if (!globalStack_.pushBack(globals_)) {
                // Deeper nesting than the fixed stack allows. Dropping the push
                // means the matching pop will restore the wrong state, so the
                // result is marked untrustworthy rather than silently wrong.
                summary_.truncated = true;
            }
            break;

        case GlobalTag::Pop:
            if (globalStack_.empty()) {
                // A pop with nothing pushed. The descriptor is unbalanced, and
                // the global state from here on does not mean what it claims.
                summary_.truncated = true;
            } else {
                globals_ = globalStack_.back();
                globalStack_.popBack();
            }
            break;

        case GlobalTag::PhysicalMin:
        case GlobalTag::PhysicalMax:
        case GlobalTag::UnitExponent:
        case GlobalTag::Unit:
            // Physical units describe how to scale a value for display. Nothing
            // here presents values to a person, so they are read and discarded.
            break;

        default:
            break;
    }
}

void ReportDescriptorParser::handleLocalItem(std::uint8_t tag, std::uint32_t unsignedValue,
                                             std::uint8_t dataSize) noexcept {
    switch (static_cast<LocalTag>(tag)) {
        case LocalTag::Usage:
            // A four-byte usage carries its own page in the upper half. Keeping
            // the raw value and splitting it when the field is emitted avoids
            // having to know the current page here, which may still change.
            if (dataSize == 4 || unsignedValue >= kExtendedUsageThreshold) {
                if (!usages_.pushBack(unsignedValue)) {
                    summary_.truncated = true;
                }
            } else if (!usages_.pushBack(unsignedValue & 0xFFFFU)) {
                summary_.truncated = true;
            }
            break;

        case LocalTag::UsageMin:
            usageMinimum_ = unsignedValue;
            break;

        case LocalTag::UsageMax:
            usageMaximum_ = unsignedValue;
            break;

        default:
            // Designator and string indices name physical controls and label
            // text; neither affects where a value sits in a report.
            break;
    }
}

void ReportDescriptorParser::handleMainItem(std::uint8_t tag, std::uint32_t itemData,
                                            IReportFieldSink& sink) noexcept {
    switch (static_cast<MainTag>(tag)) {
        case MainTag::Input:
            emitInputFields(itemData, sink);
            break;

        case MainTag::Collection:
            // The usage naming the outermost collection identifies the device
            // this group of fields belongs to. A composite device declares
            // several such collections, and without tracking which one is open
            // a keyboard's fields and a mouse's fields are indistinguishable.
            if (collectionDepth_ == 0 && !usages_.empty()) {
                const std::uint32_t rawUsage = usages_[0];

                if (rawUsage >= kExtendedUsageThreshold) {
                    applicationUsagePage_ = static_cast<std::uint16_t>(rawUsage >> 16U);
                    applicationUsage_ = static_cast<std::uint16_t>(rawUsage & 0xFFFFU);
                } else {
                    applicationUsagePage_ = globals_.usagePage;
                    applicationUsage_ = static_cast<std::uint16_t>(rawUsage);
                }
            }

            ++collectionDepth_;
            break;

        case MainTag::EndCollection:
            if (collectionDepth_ > 0) {
                --collectionDepth_;
            }
            break;

        case MainTag::Output:
        case MainTag::Feature:
            // Output and feature reports have bit streams of their own; they do
            // not displace input fields, so the input cursors are left alone.
            // The firmware sends output reports (keyboard LEDs) by a fixed
            // layout rather than by parsing them back out of the descriptor.
            break;

        default:
            break;
    }

    // Every main item consumes the local state that preceded it.
    clearLocalItems();
}

void ReportDescriptorParser::emitInputFields(std::uint32_t itemData, IReportFieldSink& sink) noexcept {
    std::uint32_t bitCount = globals_.reportSize;
    std::uint32_t elementCount = globals_.reportCount;

    if (bitCount == 0 || elementCount == 0) {
        return;
    }

    const bool isVariable = (itemData & kInputVariable) != 0;

    // A run of one-bit variables with no per-element usages is a bitmap, not a
    // list of independent fields: modifier keys, mouse buttons, an N-key
    // rollover matrix. Collapsing it into a single wide field is what lets the
    // decoders walk it against its usage range, and avoids emitting one field
    // per bit — which for a 240-key matrix would be 240 fields describing one
    // conceptual value.
    if (bitCount == 1 && usages_.size() <= 1) {
        bitCount = elementCount;
        elementCount = 1;
    }

    ReportBitCursor* cursor = cursorFor(globals_.reportId);

    if (cursor == nullptr) {
        summary_.truncated = true;
        return;
    }

    for (std::uint32_t index = 0; index < elementCount; ++index) {
        const std::uint32_t endBit = static_cast<std::uint32_t>(cursor->bitOffset) + bitCount;

        if (endBit > std::numeric_limits<std::uint16_t>::max()) {
            // A report wider than 8 kB. No real device does this; a descriptor
            // claiming it is malformed, and continuing would wrap the cursor.
            summary_.truncated = true;
            return;
        }

        ReportField field{};
        field.reportId = globals_.reportId;
        field.bitOffset = cursor->bitOffset;
        field.bitCount = static_cast<std::uint16_t>(bitCount);
        field.applicationUsage = applicationUsage_;
        field.applicationUsagePage = applicationUsagePage_;
        field.usageMinimum = usageMinimum_;
        field.usageMaximum = usageMaximum_;
        field.logicalMinimum = globals_.logicalMinimum;
        field.logicalMaximum = globals_.logicalMaximum;
        field.isConstant = (itemData & kInputConstant) != 0;
        field.isVariable = isVariable;
        field.isRelative = (itemData & kInputRelative) != 0;

        if (usages_.empty()) {
            field.usagePage = globals_.usagePage;
            field.usage = 0;
        } else {
            // Where the descriptor names fewer usages than elements, the last
            // one applies to all the remaining elements.
            const std::size_t usageIndex =
                index < usages_.size() ? static_cast<std::size_t>(index) : usages_.size() - 1;
            const std::uint32_t rawUsage = usages_[usageIndex];

            if (rawUsage >= kExtendedUsageThreshold) {
                field.usagePage = static_cast<std::uint16_t>(rawUsage >> 16U);
                field.usage = static_cast<std::uint16_t>(rawUsage & 0xFFFFU);
            } else {
                field.usagePage = globals_.usagePage;
                field.usage = static_cast<std::uint16_t>(rawUsage);
            }
        }

        sink.onInputField(field);
        ++summary_.emittedFieldCount;

        cursor->bitOffset = static_cast<std::uint16_t>(endBit);
    }
}

}  // namespace hidswitch::core::hid
