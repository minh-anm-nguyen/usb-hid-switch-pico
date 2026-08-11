#pragma once

#include "hidswitch/core/hid/ReportField.hpp"
#include "hidswitch/util/Span.hpp"
#include "hidswitch/util/StaticVector.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::core::hid {

/// Walks a HID report descriptor and emits the input fields it defines.
///
/// A report descriptor is not a data structure; it is a little stack program.
/// Global items set state that persists until changed, local items set state
/// that is cleared after every main item, collections nest, and a main item
/// takes whatever state is current and stamps out one field per report count.
/// Getting any of that wrong shifts every subsequent bit offset, which shows up
/// not as a parse failure but as a mouse that moves diagonally when pushed
/// sideways.
///
/// The parser holds only the state the walk needs and hands each finished field
/// straight to a sink. Deciding what the fields *mean* — which of them is a
/// mouse, which is a keyboard, which to ignore — belongs to the sink, so that
/// this class has exactly one reason to change: the HID specification.
///
/// It is meant to be owned by whatever manages USB devices and reused across
/// them, rather than created per descriptor. Its working state runs to a few
/// hundred bytes, which is more than belongs on a microcontroller stack.
class ReportDescriptorParser {
public:
    /// Usages a single main item may name before the rest are dropped. Real
    /// descriptors list one per report element; the largest legitimate cases
    /// here are a mouse with many buttons and a consumer control block.
    static constexpr std::size_t kMaxUsagesPerItem = 64;

    /// Distinct report IDs tracked. Each needs its own bit cursor, since each
    /// numbers its bits from zero.
    static constexpr std::size_t kMaxReportIds = 24;

    /// Depth of the global-item stack. Push and Pop are rare in keyboard and
    /// mouse descriptors but do appear in composite devices; beyond this depth
    /// a push is ignored rather than corrupting the state below it.
    static constexpr std::size_t kGlobalStackDepth = 4;

    /// What the walk found, for the caller to record against the interface.
    struct Summary {
        /// True when the descriptor declared a report ID, meaning every report
        /// from this interface is prefixed with one.
        bool usesReportIds = false;

        /// Fields handed to the sink.
        std::uint16_t emittedFieldCount = 0;

        /// Items read, well-formed or not.
        std::uint16_t itemCount = 0;

        /// True when the descriptor ended mid-item, declared a field wider than
        /// a report can be, or exceeded one of the fixed limits above. The
        /// fields emitted before that point are still valid and still reported;
        /// what follows them is not trustworthy.
        bool truncated = false;
    };

    ReportDescriptorParser() = default;

    /// Walks `descriptor`, handing every input field to `sink`.
    ///
    /// Parsing is restartable: all state is reset on entry, so one parser can
    /// serve every interface of every device that is plugged in.
    Summary parse(util::Span<const std::byte> descriptor, IReportFieldSink& sink) noexcept;

private:
    /// Descriptor state that persists until explicitly changed.
    struct GlobalItemState {
        std::uint16_t usagePage = 0;
        std::int32_t logicalMinimum = 0;
        std::int32_t logicalMaximum = 0;
        std::uint16_t reportSize = 0;
        std::uint16_t reportCount = 0;
        std::uint8_t reportId = 0;
    };

    /// Where the next input field of a given report begins.
    struct ReportBitCursor {
        std::uint8_t reportId = 0;
        std::uint16_t bitOffset = 0;
    };

    void reset() noexcept;

    void handleGlobalItem(std::uint8_t tag, std::uint32_t unsignedValue,
                          std::int32_t signedValue) noexcept;
    void handleLocalItem(std::uint8_t tag, std::uint32_t unsignedValue, std::uint8_t dataSize) noexcept;
    void handleMainItem(std::uint8_t tag, std::uint32_t itemData, IReportFieldSink& sink) noexcept;

    void emitInputFields(std::uint32_t itemData, IReportFieldSink& sink) noexcept;
    void clearLocalItems() noexcept;

    /// The bit cursor for `reportId`, creating it on first use. Returns nullptr
    /// once every slot is taken.
    [[nodiscard]] ReportBitCursor* cursorFor(std::uint8_t reportId) noexcept;

    GlobalItemState globals_{};
    util::StaticVector<GlobalItemState, kGlobalStackDepth> globalStack_{};

    std::uint32_t usageMinimum_ = 0;
    std::uint32_t usageMaximum_ = 0;
    util::StaticVector<std::uint32_t, kMaxUsagesPerItem> usages_{};

    util::StaticVector<ReportBitCursor, kMaxReportIds> reportCursors_{};

    /// Usage and page of the application collection currently open, which is
    /// what tells a mouse's fields apart from a keyboard's in a composite
    /// device that reports both.
    std::uint16_t applicationUsage_ = 0;
    std::uint16_t applicationUsagePage_ = 0;

    std::uint16_t collectionDepth_ = 0;

    Summary summary_{};
};

}  // namespace hidswitch::core::hid
