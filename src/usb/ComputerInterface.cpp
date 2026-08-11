#include "hidswitch/usb/ComputerInterface.hpp"

#include "hidswitch/usb/UsbDescriptors.hpp"
#include "hidswitch/usb/UsbIdentity.hpp"

#include <tusb.h>

#include <array>
#include <cstring>

namespace hidswitch::usb {

namespace {

/// The one listener. A file-scope pointer because the stack's callbacks are
/// free functions called from an interrupt, with nowhere to carry an object of
/// their own — there is exactly one USB device here, so one pointer is the
/// whole of what is needed.
IComputerEventListener* eventListener = nullptr;

/// Assembles a report and offers it on the given interface and report number.
[[nodiscard]] bool offerReport(InterfaceNumber interface, ReportId report,
                               util::Span<const std::byte> payload) noexcept {
    const std::uint8_t instance = toValue(interface);

    // Asked before offering, because the stack copies the payload into its own
    // buffer and would overwrite a transfer already using it.
    if (!tud_hid_n_ready(instance)) {
        return false;
    }

    return tud_hid_n_report(instance, toValue(report), payload.data(),
                            static_cast<std::uint16_t>(payload.size()));
}

}  // namespace

void PicoComputerInterface::begin() noexcept {
    tud_init(BOARD_TUD_RHPORT);
}

void PicoComputerInterface::setEventListener(IComputerEventListener* listener) noexcept {
    eventListener = listener;
}

void PicoComputerInterface::service() noexcept {
    tud_task();
}

bool PicoComputerInterface::isConnected() const noexcept {
    return tud_ready();
}

bool PicoComputerInterface::isSuspended() const noexcept {
    return tud_suspended();
}

void PicoComputerInterface::requestWakeUp() noexcept {
    tud_remote_wakeup();
}

bool PicoComputerInterface::sendKeyboardReport(const core::input::KeyboardReport& report) noexcept {
    const auto bytes = report.toWireBytes();

    return offerReport(InterfaceNumber::PrimaryHid, ReportId::Keyboard,
                       util::Span<const std::byte>(bytes));
}

bool PicoComputerInterface::sendMouseReport(const core::input::MouseReport& report) noexcept {
    // Which interface a pointer report goes to depends on what kind it is. The
    // two are separate devices as far as the computer is concerned, and sending
    // an absolute position to the relative one would move the cursor by thirty
    // thousand counts.
    const bool isRelative = report.mode() == core::input::PointerMode::Relative;

    const InterfaceNumber interface =
        isRelative ? InterfaceNumber::RelativePointer : InterfaceNumber::PrimaryHid;
    const ReportId reportId =
        isRelative ? ReportId::RelativePointer : ReportId::AbsolutePointer;

    return offerReport(interface, reportId, report.wireBytes());
}

bool PicoComputerInterface::sendConsumerControl(std::uint16_t usage) noexcept {
    // Two usages per report, of which only the first is ever populated: one
    // media key at a time is all an attached keyboard reports.
    std::array<std::byte, reportSize::kConsumerControl> payload{};
    payload[0] = static_cast<std::byte>(usage & 0xFFU);
    payload[1] = static_cast<std::byte>((usage >> 8U) & 0xFFU);

    return offerReport(InterfaceNumber::PrimaryHid, ReportId::ConsumerControl,
                       util::Span<const std::byte>(payload));
}

bool PicoComputerInterface::sendSystemControl(std::uint8_t usage) noexcept {
    const std::array<std::byte, reportSize::kSystemControl> payload{static_cast<std::byte>(usage)};

    return offerReport(InterfaceNumber::PrimaryHid, ReportId::SystemControl,
                       util::Span<const std::byte>(payload));
}

bool PicoComputerInterface::sendVendorReport(util::Span<const std::byte> payload) noexcept {
    // The interface only exists in configuration mode. Offering a report on an
    // interface the computer was never told about would be answered with an
    // error, so the mode is checked first.
    if (!isConfigurationMode(currentPersonality())) {
        return false;
    }

    return offerReport(InterfaceNumber::Configuration, ReportId::Configuration, payload);
}

}  // namespace hidswitch::usb

// The stack's device-side callbacks. Free functions with C linkage, called from
// an interrupt, which is why each does nothing but hand the event to the one
// registered listener.

extern "C" {

void tud_mount_cb() {
    using namespace hidswitch::usb;

    if (eventListener != nullptr) {
        eventListener->onComputerConnectionChanged(true);
    }
}

void tud_umount_cb() {
    using namespace hidswitch::usb;

    if (eventListener != nullptr) {
        eventListener->onComputerConnectionChanged(false);
    }
}

std::uint16_t tud_hid_get_report_cb(std::uint8_t instance, std::uint8_t reportId,
                                    hid_report_type_t reportType, std::uint8_t* buffer,
                                    std::uint16_t requestedLength) {
    static_cast<void>(instance);
    static_cast<void>(reportId);
    static_cast<void>(reportType);
    static_cast<void>(buffer);
    static_cast<void>(requestedLength);

    // Nothing here is readable on request. Returning zero refuses the transfer,
    // which is the correct answer for a device whose state the computer has no
    // business polling.
    return 0;
}

void tud_hid_set_report_cb(std::uint8_t instance, std::uint8_t reportId,
                           hid_report_type_t reportType, const std::uint8_t* buffer,
                           std::uint16_t bufferSize) {
    using namespace hidswitch::usb;

    if (eventListener == nullptr || buffer == nullptr) {
        return;
    }

    if (instance == toValue(InterfaceNumber::Configuration) &&
        reportId == toValue(ReportId::Configuration)) {
        // The one path from a computer into the firmware's own state. It exists
        // only in configuration mode, and even then the frame is checked again
        // by the admission policy before anything acts on it — an interface the
        // computer can reach is an interface an attacker can reach.
        if (!isConfigurationMode(currentPersonality())) {
            return;
        }

        // A fixed length, so that a short or over-long report is refused rather
        // than decoded from whatever follows it in memory.
        if (bufferSize != reportSize::kConfiguration) {
            return;
        }

        eventListener->onConfigurationFrameReceived(
            hidswitch::util::Span<const std::byte>(reinterpret_cast<const std::byte*>(buffer),
                                                   bufferSize));
        return;
    }

    // The only other report the device accepts: the computer setting the
    // keyboard lock lights, which is exactly one byte on the keyboard report.
    const bool isIndicatorReport = reportId == toValue(ReportId::Keyboard) && bufferSize == 1 &&
                                   reportType == HID_REPORT_TYPE_OUTPUT;

    if (isIndicatorReport) {
        eventListener->onKeyboardIndicatorsRequested(buffer[0]);
    }
}

}  // extern "C"
