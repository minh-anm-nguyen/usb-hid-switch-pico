#pragma once

#include "hidswitch/core/hid/HidInterfaceProfile.hpp"
#include "hidswitch/core/hid/ReportDescriptorParser.hpp"
#include "hidswitch/core/hid/ReportField.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::core::hid {

/// Turns the field stream from a report descriptor into a usable profile.
///
/// The parser answers "what does this descriptor contain"; this answers "which
/// of it do we care about, and where is it". Splitting the two is what lets the
/// parser stay a faithful implementation of the HID specification while the
/// recognition rules here stay free to be pragmatic — and they have to be,
/// because real devices are pragmatic. A gaming keyboard declares a mouse
/// collection it never uses; a wireless receiver presents four keyboards behind
/// one interface; a keyboard puts its media keys in a second collection with a
/// different report ID.
///
/// Recognition works outside in. The enclosing application collection says what
/// kind of device a field belongs to, and only then does the field's own usage
/// say which value it is. Judging by the field alone would confuse a button on
/// a mouse with a button on a keyboard's integrated pointing stick, since the
/// two are declared identically.
class InterfaceProfileBuilder final : public IReportFieldSink {
public:
    InterfaceProfileBuilder() = default;

    /// Reads `descriptor` with `parser` and absorbs everything it defines,
    /// discarding whatever this builder held before.
    ///
    /// The two steps belong together — the profile needs the parser's verdict
    /// on report IDs, and forgetting to pass it on would leave every offset out
    /// by the width of a report ID byte — so they are offered as one call.
    ReportDescriptorParser::Summary build(ReportDescriptorParser& parser,
                                          util::Span<const std::byte> descriptor) noexcept;

    void onInputField(const ReportField& field) override;

    void onDescriptorComplete() override;

    /// Records that the descriptor declared report IDs, which the parser
    /// discovers and the profile needs in order to know whether to strip a
    /// leading byte from every report.
    void setUsesReportIds(bool usesReportIds) noexcept {
        profile_.usesReportIds = usesReportIds;
    }

    [[nodiscard]] const HidInterfaceProfile& profile() const noexcept { return profile_; }

    /// Discards everything learned, so one builder can serve every interface of
    /// every device that is plugged in.
    void reset() noexcept;

private:
    /// Which application collection a field sits in, reduced to the handful of
    /// device kinds this firmware acts on.
    enum class DeviceClass : std::uint8_t {
        Unrecognised,
        Mouse,
        Keyboard,
        ConsumerControl,
        SystemControl,
    };

    [[nodiscard]] static DeviceClass classifyEnclosingCollection(const ReportField& field) noexcept;

    void absorbMouseField(const ReportField& field) noexcept;
    void absorbKeyboardField(const ReportField& field) noexcept;
    void absorbConsumerControlField(const ReportField& field) noexcept;
    void absorbSystemControlField(const ReportField& field) noexcept;

    /// The keyboard record for `reportId`, creating it on first sight. Returns
    /// nullptr once every slot is taken.
    [[nodiscard]] KeyboardProfile* keyboardForReport(std::uint8_t reportId) noexcept;

    void routeReport(std::uint8_t reportId, ReportKind kind) noexcept;

    HidInterfaceProfile profile_;

    /// Bit position just past the button field, so that the padding declared
    /// immediately after it can be folded in. Several mice declare three
    /// buttons and five constant bits where a byte of eight buttons was meant.
    std::uint16_t bitAfterMouseButtons_ = 0;
};

}  // namespace hidswitch::core::hid
