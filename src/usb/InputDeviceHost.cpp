#include "hidswitch/usb/InputDeviceHost.hpp"

#include "hidswitch/core/hid/ReportValueExtractor.hpp"
#include "hidswitch/platform/rp2/Pinout.hpp"

#include <pio_usb.h>
#include <tusb.h>

namespace hidswitch::usb {

namespace {

using core::hid::HidInterfaceProfile;
using core::hid::InterfaceProfileBuilder;
using core::hid::KeyboardReportRouter;
using core::hid::PointerMovement;
using core::hid::PointerReportDecoder;
using core::hid::ReportDescriptorParser;
using core::hid::ReportKind;
using core::input::KeyboardReport;

/// Everything the host layer knows, in one place.
///
/// File-scope because the stack's callbacks are free functions called from an
/// interrupt with nowhere to carry a receiver. There is one host port on the
/// device, so one instance of this is all there ever is.
struct HostState {
    /// One interface's identity and what was learned about it.
    struct TrackedInterface {
        std::uint8_t deviceAddress = 0;
        std::uint8_t instance = 0;
        HidInterfaceProfile profile;

        /// True when the interface was switched to the boot protocol, which
        /// fixes its report layout regardless of what its descriptor said.
        bool usesBootProtocol = false;

        /// Which keyboard slot this interface's reports are merged into.
        std::size_t keyboardSlot = 0;
    };

    util::StaticVector<TrackedInterface, PicoInputDeviceHost::kMaxTrackedInterfaces> interfaces;

    ReportDescriptorParser parser;
    InterfaceProfileBuilder profileBuilder;
    KeyboardReportRouter keyboardRouter;

    IInputDeviceListener* listener = nullptr;
    InputDevicePolicy policy;

    /// The address and instance of the keyboard whose lock lights are set.
    /// Only one is driven, since they would all show the same thing.
    std::uint8_t indicatorDeviceAddress = 0;
    std::uint8_t indicatorInstance = 0;
    bool hasIndicatorKeyboard = false;

    /// The buttons most recently reported, carried forward for devices that
    /// report movement without them.
    std::uint8_t lastPointerButtons = 0;

    /// Keyboard slots handed out in order of appearance. Stable for as long as
    /// a device stays plugged in, which is what the aggregator needs.
    std::size_t nextKeyboardSlot = 0;
};

HostState& hostState() {
    static HostState state;
    return state;
}

/// The tracked entry for an interface, or nullptr.
HostState::TrackedInterface* findInterface(std::uint8_t deviceAddress,
                                           std::uint8_t instance) noexcept {
    for (HostState::TrackedInterface& tracked : hostState().interfaces) {
        if (tracked.deviceAddress == deviceAddress && tracked.instance == instance) {
            return &tracked;
        }
    }

    return nullptr;
}

/// Whether a keyboard or pointer is currently attached, for the light and for
/// the port rule.
void reportPresence() noexcept {
    HostState& state = hostState();
    bool hasKeyboard = false;
    bool hasPointer = false;

    for (const HostState::TrackedInterface& tracked : state.interfaces) {
        hasKeyboard = hasKeyboard || !tracked.profile.keyboards.empty();
        hasPointer = hasPointer || tracked.profile.mouse.isPresent;
    }

    if (state.listener != nullptr) {
        state.listener->onDevicePresenceChanged(hasKeyboard, hasPointer);
    }
}

/// Reads a consumer control report and hands over the usage it names.
void deliverConsumerControl(const HidInterfaceProfile& profile,
                            util::Span<const std::byte> reportBody) noexcept {
    HostState& state = hostState();

    if (state.listener == nullptr) {
        return;
    }

    if (profile.consumerControl.isBitmap) {
        // One bit per control. The first set bit wins: a keyboard reports one
        // media key at a time, and the report carries room for one.
        for (std::size_t bit = 0; bit < core::hid::ConsumerControlProfile::kMaxBits; ++bit) {
            const std::size_t byteIndex = bit / 8U;

            if (byteIndex >= reportBody.size()) {
                break;
            }

            const auto mask = static_cast<std::uint8_t>(1U << (bit % 8U));

            if ((static_cast<std::uint8_t>(reportBody[byteIndex]) & mask) != 0) {
                state.listener->onConsumerControl(profile.consumerControl.usageByBit[bit]);
                return;
            }
        }

        // Nothing set means every media key was released.
        state.listener->onConsumerControl(0);
        return;
    }

    // An array of usage codes, which is how most keyboards report media keys.
    state.listener->onConsumerControl(
        static_cast<std::uint16_t>(core::hid::readUnsignedValue(reportBody,
                                                                profile.consumerControl.arrayValue)));
}

}  // namespace

void PicoInputDeviceHost::begin(const InputDevicePolicy& policy) noexcept {
    hostState().policy = policy;

    static pio_usb_configuration_t configuration = PIO_USB_DEFAULT_CONFIG;
    configuration.pin_dp = platform::rp2::pins::kUsbHostDataPlus;

    tuh_configure(BOARD_TUH_RHPORT, TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &configuration);

    // Devices are asked for their full report descriptor by default, rather
    // than being put straight into the boot protocol. The descriptor is what
    // makes extra buttons, high-resolution scrolling and media keys work; boot
    // mode is the fallback for devices whose descriptors cannot be read.
    tuh_hid_set_default_protocol(HID_PROTOCOL_REPORT);

    tuh_init(BOARD_TUH_RHPORT);
}

void PicoInputDeviceHost::service() noexcept {
    if (tuh_inited()) {
        tuh_task();
    }
}

void PicoInputDeviceHost::setListener(IInputDeviceListener* listener) noexcept {
    hostState().listener = listener;
}

void PicoInputDeviceHost::setPolicy(const InputDevicePolicy& policy) noexcept {
    hostState().policy = policy;
}

bool PicoInputDeviceHost::setKeyboardIndicators(std::uint8_t indicatorBits) noexcept {
    HostState& state = hostState();

    if (!state.hasIndicatorKeyboard) {
        return false;
    }

    static std::uint8_t requested = 0;
    requested = indicatorBits;

    return tuh_hid_set_report(state.indicatorDeviceAddress, state.indicatorInstance, 0,
                              HID_REPORT_TYPE_OUTPUT, &requested, sizeof(requested));
}

bool PicoInputDeviceHost::hasKeyboard() const noexcept {
    for (const HostState::TrackedInterface& tracked : hostState().interfaces) {
        if (!tracked.profile.keyboards.empty()) {
            return true;
        }
    }

    return false;
}

bool PicoInputDeviceHost::hasPointer() const noexcept {
    for (const HostState::TrackedInterface& tracked : hostState().interfaces) {
        if (tracked.profile.mouse.isPresent) {
            return true;
        }
    }

    return false;
}

}  // namespace hidswitch::usb

// The stack's host-side callbacks.

extern "C" {

void tuh_hid_mount_cb(std::uint8_t deviceAddress, std::uint8_t instance,
                      const std::uint8_t* descriptor, std::uint16_t descriptorLength) {
    using namespace hidswitch::usb;

    HostState& state = hostState();

    if (state.interfaces.isFull()) {
        return;
    }

    HostState::TrackedInterface tracked;
    tracked.deviceAddress = deviceAddress;
    tracked.instance = instance;

    state.profileBuilder.build(
        state.parser,
        hidswitch::util::Span<const std::byte>(reinterpret_cast<const std::byte*>(descriptor),
                                               descriptorLength));
    tracked.profile = state.profileBuilder.profile();

    // An interface that produced nothing usable is not tracked at all. Several
    // devices present vendor interfaces for their own configuration software,
    // and holding a slot for one would deny it to something that matters.
    if (tracked.profile.isEmpty()) {
        return;
    }

    const bool hasKeyboard = !tracked.profile.keyboards.empty();
    const bool hasPointer = tracked.profile.mouse.isPresent;

    // The port rule, for devices that misbehave when a keyboard and a mouse
    // share one port. Refusing here means the device is enumerated and then
    // ignored, which is the closest thing to "not plugged in" available.
    if (state.policy.enforceDevicePorts) {
        if (hasKeyboard && !state.policy.isFirstBoard) {
            return;
        }

        if (hasPointer && !hasKeyboard && state.policy.isFirstBoard) {
            return;
        }
    }

    const bool wantsBootProtocol = (hasKeyboard && state.policy.forceKeyboardBootProtocol) ||
                                   (hasPointer && !hasKeyboard &&
                                    state.policy.forcePointerBootProtocol);

    if (wantsBootProtocol) {
        tuh_hid_set_protocol(deviceAddress, instance, HID_PROTOCOL_BOOT);
        tracked.usesBootProtocol = true;
    }

    if (hasKeyboard) {
        tracked.keyboardSlot = state.nextKeyboardSlot;

        if (state.nextKeyboardSlot + 1 < PicoInputDeviceHost::kMaxKeyboardSlots) {
            ++state.nextKeyboardSlot;
        }

        // Only one keyboard's lights are driven; they would all show the same
        // thing, and writing to several costs a transfer each.
        if (!state.hasIndicatorKeyboard) {
            state.indicatorDeviceAddress = deviceAddress;
            state.indicatorInstance = instance;
            state.hasIndicatorKeyboard = true;
        }
    }

    static_cast<void>(state.interfaces.pushBack(tracked));

    reportPresence();

    // Nothing arrives until the first read is asked for, and each report has to
    // ask for the next.
    tuh_hid_receive_report(deviceAddress, instance);
}

void tuh_hid_umount_cb(std::uint8_t deviceAddress, std::uint8_t instance) {
    using namespace hidswitch::usb;

    HostState& state = hostState();

    hidswitch::util::StaticVector<HostState::TrackedInterface,
                                  PicoInputDeviceHost::kMaxTrackedInterfaces>
        remaining;

    for (const HostState::TrackedInterface& tracked : state.interfaces) {
        if (tracked.deviceAddress != deviceAddress || tracked.instance != instance) {
            static_cast<void>(remaining.pushBack(tracked));
        }
    }

    state.interfaces = remaining;

    if (state.hasIndicatorKeyboard && state.indicatorDeviceAddress == deviceAddress &&
        state.indicatorInstance == instance) {
        state.hasIndicatorKeyboard = false;
    }

    reportPresence();
}

void tuh_hid_set_protocol_complete_cb(std::uint8_t deviceAddress, std::uint8_t instance,
                                      std::uint8_t protocol) {
    using namespace hidswitch::usb;

    HostState::TrackedInterface* tracked = findInterface(deviceAddress, instance);

    if (tracked != nullptr) {
        // Recorded when the stack confirms it, rather than when it was asked
        // for: a device that refuses the request keeps its own layout, and
        // decoding it as boot-protocol would produce nonsense.
        tracked->usesBootProtocol = protocol == HID_PROTOCOL_BOOT;
    }
}

void tuh_hid_report_received_cb(std::uint8_t deviceAddress, std::uint8_t instance,
                                const std::uint8_t* report, std::uint16_t length) {
    using namespace hidswitch::usb;

    HostState& state = hostState();
    HostState::TrackedInterface* tracked = findInterface(deviceAddress, instance);

    if (tracked == nullptr || state.listener == nullptr) {
        // Still ask for the next one. A device whose interface was refused
        // keeps sending, and letting the queue stall would wedge the port.
        tuh_hid_receive_report(deviceAddress, instance);
        return;
    }

    const auto rawReport = hidswitch::util::Span<const std::byte>(
        reinterpret_cast<const std::byte*>(report), length);

    const HidInterfaceProfile& profile = tracked->profile;

    // Which kind of report this is comes from the profile, not from what the
    // device called itself. A programmable keyboard's pointer reports arrive on
    // an interface that announces itself as a keyboard.
    const std::uint8_t reportId =
        profile.usesReportIds && length > 0 ? static_cast<std::uint8_t>(report[0]) : 0;

    const auto reportBody = profile.usesReportIds ? rawReport.subspan(1) : rawReport;

    switch (profile.kindOfReport(reportId)) {
        case ReportKind::Keyboard: {
            KeyboardReport decoded;

            if (state.keyboardRouter.decode(rawReport, profile, tracked->usesBootProtocol, decoded)
                    .decoded) {
                state.listener->onKeyboardReport(tracked->keyboardSlot, decoded);
            }

            break;
        }

        case ReportKind::Mouse: {
            PointerMovement movement;

            const bool decoded =
                tracked->usesBootProtocol
                    ? PointerReportDecoder::decodeBootProtocol(reportBody, movement)
                    : PointerReportDecoder::decode(reportBody, profile.mouse,
                                                   state.lastPointerButtons, movement);

            if (decoded) {
                state.lastPointerButtons = movement.buttons;
                state.listener->onPointerMovement(movement);
            }

            break;
        }

        case ReportKind::ConsumerControl:
            deliverConsumerControl(profile, reportBody);
            break;

        case ReportKind::SystemControl:
            if (!reportBody.empty()) {
                state.listener->onSystemControl(static_cast<std::uint8_t>(reportBody[0]));
            }

            break;

        case ReportKind::Unknown:
            break;
    }

    tuh_hid_receive_report(deviceAddress, instance);
}

}  // extern "C"
