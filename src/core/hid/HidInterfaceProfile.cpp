#include "hidswitch/core/hid/HidInterfaceProfile.hpp"

namespace hidswitch::core::hid {

ReportKind HidInterfaceProfile::kindOfReport(std::uint8_t reportId) const noexcept {
    for (const ReportRouting& routing : reportRoutings) {
        if (routing.reportId == reportId) {
            return routing.kind;
        }
    }

    return ReportKind::Unknown;
}

const KeyboardProfile* HidInterfaceProfile::keyboardForReport(std::uint8_t reportId) const noexcept {
    if (keyboards.empty()) {
        return nullptr;
    }

    // With only one keyboard there is nothing to choose between, and matching
    // on the ID would reject reports from devices that declare one ID in their
    // descriptor and send another. Several wireless receivers do exactly that.
    if (keyboards.size() == 1 || !usesReportIds) {
        return &keyboards[0];
    }

    for (const KeyboardProfile& keyboard : keyboards) {
        if (keyboard.reportId == reportId) {
            return &keyboard;
        }
    }

    // An unrecognised ID falls back to the first keyboard rather than dropping
    // the report. A keystroke decoded against a slightly wrong layout is
    // recoverable; a keyboard that appears dead is not.
    return &keyboards[0];
}

bool HidInterfaceProfile::isEmpty() const noexcept {
    return !mouse.isPresent && keyboards.empty() && !consumerControl.isPresent &&
           !systemControl.isPresent;
}

void HidInterfaceProfile::clear() noexcept {
    usesReportIds = false;
    mouse = MouseProfile{};
    keyboards.clear();
    consumerControl = ConsumerControlProfile{};
    systemControl = SystemControlProfile{};
    reportRoutings.clear();
}

}  // namespace hidswitch::core::hid
