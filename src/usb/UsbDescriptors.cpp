#include "hidswitch/usb/UsbDescriptors.hpp"

#include "hidswitch/usb/UsbIdentity.hpp"

#include <pico/unique_id.h>
#include <tusb.h>

#include <array>
#include <cstring>

namespace hidswitch::usb {

namespace {

DevicePersonality activePersonality = DevicePersonality::Normal;

/// A pointer that reports where it is rather than how far it has moved.
///
/// The device's defining choice. A relative pointer tells the computer only
/// that the hand moved; the firmware would never know where the cursor ended
/// up, so it could not tell when the cursor reached the edge of the screen —
/// and reaching the edge is what hands control to the other computer.
///
/// The trailing constant byte carries no data the computer reads. It exists so
/// that the absolute and relative reports are the same length and can share one
/// structure inside the firmware, and so that the mode a report was built for
/// travels with it.
#define HIDSWITCH_POINTER_DESCRIPTOR(RELATIVE_OR_ABSOLUTE, COORDINATE_MINIMUM, ...)                \
    HID_USAGE_PAGE(HID_USAGE_PAGE_DESKTOP),                                                        \
    HID_USAGE(HID_USAGE_DESKTOP_MOUSE),                                                            \
    HID_COLLECTION(HID_COLLECTION_APPLICATION),                                                    \
        __VA_ARGS__                                                                                \
        HID_USAGE(HID_USAGE_DESKTOP_POINTER),                                                      \
        HID_COLLECTION(HID_COLLECTION_PHYSICAL),                                                   \
            HID_USAGE_PAGE(HID_USAGE_PAGE_BUTTON),                                                 \
            HID_USAGE_MIN(1),                                                                      \
            HID_USAGE_MAX(8),                                                                      \
            HID_LOGICAL_MIN(0),                                                                    \
            HID_LOGICAL_MAX(1),                                                                    \
            HID_REPORT_COUNT(8),                                                                   \
            HID_REPORT_SIZE(1),                                                                    \
            HID_INPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE),                                     \
            HID_USAGE_PAGE(HID_USAGE_PAGE_DESKTOP),                                                \
            HID_USAGE(HID_USAGE_DESKTOP_X),                                                        \
            HID_USAGE(HID_USAGE_DESKTOP_Y),                                                        \
            COORDINATE_MINIMUM,                                                                    \
            HID_LOGICAL_MAX_N(0x7FFF, 2),                                                          \
            HID_REPORT_SIZE(16),                                                                   \
            HID_REPORT_COUNT(2),                                                                   \
            HID_INPUT(HID_DATA | HID_VARIABLE | RELATIVE_OR_ABSOLUTE),                             \
            HID_USAGE(HID_USAGE_DESKTOP_WHEEL),                                                    \
            HID_LOGICAL_MIN(0x81),                                                                 \
            HID_LOGICAL_MAX(0x7F),                                                                 \
            HID_REPORT_COUNT(1),                                                                   \
            HID_REPORT_SIZE(8),                                                                    \
            HID_INPUT(HID_DATA | HID_VARIABLE | HID_RELATIVE),                                     \
            HID_USAGE_PAGE(HID_USAGE_PAGE_CONSUMER),                                               \
            HID_LOGICAL_MIN(0x81),                                                                 \
            HID_LOGICAL_MAX(0x7F),                                                                 \
            HID_REPORT_COUNT(1),                                                                   \
            HID_REPORT_SIZE(8),                                                                    \
            HID_USAGE_N(HID_USAGE_CONSUMER_AC_PAN, 2),                                             \
            HID_INPUT(HID_DATA | HID_VARIABLE | HID_RELATIVE),                                     \
            HID_REPORT_COUNT(1),                                                                   \
            HID_REPORT_SIZE(8),                                                                    \
            HID_INPUT(HID_CONSTANT),                                                               \
        HID_COLLECTION_END,                                                                        \
    HID_COLLECTION_END

/// Media and browser keys.
///
/// The usage range is left wide rather than enumerating the individual keys,
/// because the firmware forwards whatever an attached keyboard reports without
/// needing to know what each code means.
#define HIDSWITCH_CONSUMER_DESCRIPTOR(...)                                                         \
    HID_USAGE_PAGE(HID_USAGE_PAGE_CONSUMER),                                                       \
    HID_USAGE(HID_USAGE_CONSUMER_CONTROL),                                                         \
    HID_COLLECTION(HID_COLLECTION_APPLICATION),                                                    \
        __VA_ARGS__                                                                                \
        HID_LOGICAL_MIN(0x00),                                                                     \
        HID_LOGICAL_MAX_N(0x0FFF, 2),                                                              \
        HID_USAGE_MIN(0x00),                                                                       \
        HID_USAGE_MAX_N(0x0FFF, 2),                                                                \
        HID_REPORT_SIZE(16),                                                                       \
        HID_REPORT_COUNT(2),                                                                       \
        HID_INPUT(HID_DATA | HID_ARRAY | HID_ABSOLUTE),                                            \
    HID_COLLECTION_END

/// Sleep, wake and shut down.
#define HIDSWITCH_SYSTEM_DESCRIPTOR(...)                                                           \
    HID_USAGE_PAGE(HID_USAGE_PAGE_DESKTOP),                                                        \
    HID_USAGE(HID_USAGE_DESKTOP_SYSTEM_CONTROL),                                                   \
    HID_COLLECTION(HID_COLLECTION_APPLICATION),                                                    \
        __VA_ARGS__                                                                                \
        HID_LOGICAL_MIN(0x00),                                                                     \
        HID_LOGICAL_MAX(0xFF),                                                                     \
        HID_REPORT_COUNT(1),                                                                       \
        HID_REPORT_SIZE(8),                                                                        \
        HID_INPUT(HID_DATA | HID_ARRAY | HID_ABSOLUTE),                                            \
    HID_COLLECTION_END

/// The settings channel.
///
/// A vendor-defined collection carrying whole serial frames in both directions,
/// so that a message from the configuration page reaches the peer board without
/// being translated on the way. Browsers can open a vendor HID interface
/// without a driver, which is what makes a configuration page in a browser
/// possible at all.
#define HIDSWITCH_CONFIGURATION_DESCRIPTOR(...)                                                    \
    HID_USAGE_PAGE_N(HID_USAGE_PAGE_VENDOR, 2),                                                    \
    HID_USAGE(0x10),                                                                               \
    HID_COLLECTION(HID_COLLECTION_APPLICATION),                                                    \
        __VA_ARGS__                                                                                \
        HID_LOGICAL_MIN(0x80),                                                                     \
        HID_LOGICAL_MAX(0x7F),                                                                     \
        HID_REPORT_COUNT(12),                                                                      \
        HID_REPORT_SIZE(8),                                                                        \
        HID_USAGE(0x10),                                                                           \
        HID_INPUT(HID_DATA | HID_ARRAY | HID_ABSOLUTE),                                            \
        HID_USAGE(0x10),                                                                           \
        HID_OUTPUT(HID_DATA | HID_ARRAY | HID_ABSOLUTE),                                           \
    HID_COLLECTION_END

/// Everything the primary interface offers, in one descriptor. Four devices
/// behind one endpoint, told apart by the report identifier that prefixes each.
const std::uint8_t primaryHidReport[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(toValue(ReportId::Keyboard))),
    HIDSWITCH_POINTER_DESCRIPTOR(HID_ABSOLUTE, HID_LOGICAL_MIN(0),
                                 HID_REPORT_ID(toValue(ReportId::AbsolutePointer))),
    HIDSWITCH_CONSUMER_DESCRIPTOR(HID_REPORT_ID(toValue(ReportId::ConsumerControl))),
    HIDSWITCH_SYSTEM_DESCRIPTOR(HID_REPORT_ID(toValue(ReportId::SystemControl))),
};

const std::uint8_t relativePointerReport[] = {
    HIDSWITCH_POINTER_DESCRIPTOR(HID_RELATIVE, HID_LOGICAL_MIN_N(-32767, 2),
                                 HID_REPORT_ID(toValue(ReportId::RelativePointer))),
};

const std::uint8_t configurationReport[] = {
    HIDSWITCH_CONFIGURATION_DESCRIPTOR(HID_REPORT_ID(toValue(ReportId::Configuration))),
};

const tusb_desc_device_t normalDeviceDescriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = identity::kVendorId,
    .idProduct = identity::kProductId,
    .bcdDevice = 0x0100,
    .iManufacturer = 0x01,
    .iProduct = 0x02,
    .iSerialNumber = 0x03,
    .bNumConfigurations = 0x01,
};

const tusb_desc_device_t configurationDeviceDescriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = identity::kConfigurationVendorId,
    .idProduct = identity::kConfigurationProductId,
    .bcdDevice = 0x0100,
    .iManufacturer = 0x01,
    .iProduct = 0x02,
    .iSerialNumber = 0x03,
    .bNumConfigurations = 0x01,
};

// Endpoint addresses. The high bit marks a direction, so an input and an output
// endpoint may share a number without colliding.
constexpr std::uint8_t kPrimaryHidEndpoint = 0x81;
constexpr std::uint8_t kRelativePointerEndpoint = 0x82;
constexpr std::uint8_t kConfigurationEndpoint = 0x83;
constexpr std::uint8_t kDiskOutEndpoint = 0x04;
constexpr std::uint8_t kDiskInEndpoint = 0x84;

constexpr std::uint8_t kNormalInterfaceCount = 2;
constexpr std::uint8_t kConfigurationInterfaceCount = 4;

constexpr std::uint16_t kNormalConfigurationLength = TUD_CONFIG_DESC_LEN + 2 * TUD_HID_DESC_LEN;
constexpr std::uint16_t kConfigurationModeLength =
    TUD_CONFIG_DESC_LEN + 3 * TUD_HID_DESC_LEN + TUD_MSC_DESC_LEN;

/// Polling interval in milliseconds. One is the shortest a full-speed device
/// may ask for, and the difference is felt directly: it sets the ceiling on how
/// often the pointer can move.
constexpr std::uint8_t kPollingIntervalMilliseconds = 1;

/// Current drawn, in milliamps. Declared generously because the device powers
/// whatever keyboard or mouse is plugged into it as well as itself.
constexpr std::uint16_t kMaximumCurrentMilliamps = 500;

enum StringIndex : std::uint8_t {
    kLanguage = 0,
    kManufacturer,
    kProduct,
    kSerialNumber,
    kRelativePointerName,
    kConfigurationName,
    kDiskName,
};

const char* const stringDescriptors[] = {
    "",                     // Replaced by the language identifier.
    "Minh Nguyen",          // Manufacturer.
    "USB HID Switch",       // Product.
    "",                     // Replaced by the chip's unique identifier.
    "HID Switch Pointer",   // The relative pointer interface.
    "HID Switch Settings",  // The configuration interface.
    "HID Switch Disk",      // The configuration disk.
};

const std::uint8_t normalConfiguration[] = {
    TUD_CONFIG_DESCRIPTOR(1, kNormalInterfaceCount, 0, kNormalConfigurationLength,
                          TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, kMaximumCurrentMilliamps),

    TUD_HID_DESCRIPTOR(toValue(InterfaceNumber::PrimaryHid), kProduct, HID_ITF_PROTOCOL_NONE,
                       sizeof(primaryHidReport), kPrimaryHidEndpoint, CFG_TUD_HID_EP_BUFSIZE,
                       kPollingIntervalMilliseconds),

    TUD_HID_DESCRIPTOR(toValue(InterfaceNumber::RelativePointer), kRelativePointerName,
                       HID_ITF_PROTOCOL_NONE, sizeof(relativePointerReport),
                       kRelativePointerEndpoint, CFG_TUD_HID_EP_BUFSIZE,
                       kPollingIntervalMilliseconds),
};

const std::uint8_t configurationModeConfiguration[] = {
    TUD_CONFIG_DESCRIPTOR(1, kConfigurationInterfaceCount, 0, kConfigurationModeLength,
                          TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, kMaximumCurrentMilliamps),

    TUD_HID_DESCRIPTOR(toValue(InterfaceNumber::PrimaryHid), kProduct, HID_ITF_PROTOCOL_NONE,
                       sizeof(primaryHidReport), kPrimaryHidEndpoint, CFG_TUD_HID_EP_BUFSIZE,
                       kPollingIntervalMilliseconds),

    TUD_HID_DESCRIPTOR(toValue(InterfaceNumber::RelativePointer), kRelativePointerName,
                       HID_ITF_PROTOCOL_NONE, sizeof(relativePointerReport),
                       kRelativePointerEndpoint, CFG_TUD_HID_EP_BUFSIZE,
                       kPollingIntervalMilliseconds),

    TUD_HID_DESCRIPTOR(toValue(InterfaceNumber::Configuration), kConfigurationName,
                       HID_ITF_PROTOCOL_NONE, sizeof(configurationReport), kConfigurationEndpoint,
                       CFG_TUD_HID_EP_BUFSIZE, kPollingIntervalMilliseconds),

    TUD_MSC_DESCRIPTOR(toValue(InterfaceNumber::ConfigurationDisk), kDiskName, kDiskOutEndpoint,
                       kDiskInEndpoint, 64),
};

/// Assembled once on first request and reused. The stack asks for a string from
/// an interrupt and expects the storage to outlive the call.
std::uint16_t stringBuffer[32];

}  // namespace

void selectPersonality(DevicePersonality personality) noexcept {
    activePersonality = personality;
}

DevicePersonality currentPersonality() noexcept {
    return activePersonality;
}

}  // namespace hidswitch::usb

// The stack's callbacks. Plain C linkage, called from interrupt context, and
// expected to hand back storage that outlives the call — which is why every
// descriptor above has static storage duration.

extern "C" {

const std::uint8_t* tud_descriptor_device_cb() {
    using namespace hidswitch::usb;

    if (isConfigurationMode(currentPersonality())) {
        return reinterpret_cast<const std::uint8_t*>(&configurationDeviceDescriptor);
    }

    return reinterpret_cast<const std::uint8_t*>(&normalDeviceDescriptor);
}

const std::uint8_t* tud_hid_descriptor_report_cb(std::uint8_t instance) {
    using namespace hidswitch::usb;

    switch (static_cast<InterfaceNumber>(instance)) {
        case InterfaceNumber::RelativePointer:
            return relativePointerReport;

        case InterfaceNumber::Configuration:
            // Only ever asked for in configuration mode, since the interface
            // does not exist otherwise.
            return configurationReport;

        default:
            return primaryHidReport;
    }
}

const std::uint8_t* tud_descriptor_configuration_cb(std::uint8_t index) {
    using namespace hidswitch::usb;

    static_cast<void>(index);

    if (isConfigurationMode(currentPersonality())) {
        return configurationModeConfiguration;
    }

    return normalConfiguration;
}

const std::uint16_t* tud_descriptor_string_cb(std::uint8_t index, std::uint16_t languageId) {
    using namespace hidswitch::usb;

    static_cast<void>(languageId);

    // Each board reports the identifier burned into its own chip, so that two
    // of these plugged into one computer are told apart.
    static char serialNumber[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1] = {};

    if (serialNumber[0] == '\0') {
        pico_get_unique_board_id_string(serialNumber, sizeof(serialNumber));
    }

    std::uint8_t characterCount = 0;

    if (index == kLanguage) {
        // English, as the only language the strings are written in.
        stringBuffer[1] = 0x0409;
        characterCount = 1;
    } else {
        if (index >= (sizeof(stringDescriptors) / sizeof(stringDescriptors[0]))) {
            return nullptr;
        }

        const char* text = index == kSerialNumber ? serialNumber : stringDescriptors[index];
        const std::size_t length = std::strlen(text);

        // The buffer holds a header word and thirty-one characters. A longer
        // string is truncated rather than overrunning it.
        characterCount = static_cast<std::uint8_t>(length > 31 ? 31 : length);

        for (std::uint8_t position = 0; position < characterCount; ++position) {
            stringBuffer[1 + position] = static_cast<std::uint16_t>(text[position]);
        }
    }

    // The first word is a length in bytes, including itself, and a type.
    stringBuffer[0] = static_cast<std::uint16_t>((TUSB_DESC_STRING << 8) | (2 * characterCount + 2));

    return stringBuffer;
}

}  // extern "C"
