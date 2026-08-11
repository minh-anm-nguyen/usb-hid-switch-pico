#include "hidswitch/core/hid/InterfaceProfileBuilder.hpp"

#include "hidswitch/core/hid/HidUsage.hpp"

namespace hidswitch::core::hid {

namespace {

/// A field wider than this, declared as a bitmap, is an N-key rollover matrix
/// rather than anything else a keyboard reports. Nothing else on a keyboard
/// needs more than a byte.
constexpr std::uint16_t kKeyMatrixMinimumBits = 33;

/// The modifier byte is at most this wide. Together with its usage range
/// covering the left control usage, that is what identifies it.
constexpr std::uint16_t kModifierMaximumBits = 8;

/// Fills in a location from the field that was found to occupy it.
[[nodiscard]] ReportValueLocation locationOf(const ReportField& field) noexcept {
    ReportValueLocation location;
    location.bitOffset = field.bitOffset;
    location.bitCount = field.bitCount;
    location.isSigned = field.isSigned();
    location.isPresent = true;
    return location;
}

}  // namespace

void InterfaceProfileBuilder::reset() noexcept {
    profile_.clear();
    bitAfterMouseButtons_ = 0;
}

ReportDescriptorParser::Summary InterfaceProfileBuilder::build(
    ReportDescriptorParser& parser, util::Span<const std::byte> descriptor) noexcept {
    reset();

    const ReportDescriptorParser::Summary summary = parser.parse(descriptor, *this);
    setUsesReportIds(summary.usesReportIds);

    return summary;
}

InterfaceProfileBuilder::DeviceClass InterfaceProfileBuilder::classifyEnclosingCollection(
    const ReportField& field) noexcept {
    // Both halves are tested. The usage numbers collide across pages — usage
    // 0x01 is a pointer on the desktop page and a consumer control on the
    // consumer page — so matching on the usage alone would put media keys and
    // mice in the same bucket.
    if (field.applicationUsagePage == toValue(UsagePage::GenericDesktop)) {
        switch (static_cast<DesktopUsage>(field.applicationUsage)) {
            case DesktopUsage::Mouse:
            case DesktopUsage::Pointer:
                return DeviceClass::Mouse;

            case DesktopUsage::Keyboard:
            case DesktopUsage::Keypad:
                return DeviceClass::Keyboard;

            case DesktopUsage::SystemControl:
                return DeviceClass::SystemControl;

            default:
                return DeviceClass::Unrecognised;
        }
    }

    if (field.applicationUsagePage == toValue(UsagePage::Consumer) &&
        field.applicationUsage == toValue(ConsumerUsage::ConsumerControl)) {
        return DeviceClass::ConsumerControl;
    }

    return DeviceClass::Unrecognised;
}

void InterfaceProfileBuilder::onInputField(const ReportField& field) {
    switch (classifyEnclosingCollection(field)) {
        case DeviceClass::Mouse:
            absorbMouseField(field);
            break;

        case DeviceClass::Keyboard:
            absorbKeyboardField(field);
            break;

        case DeviceClass::ConsumerControl:
            absorbConsumerControlField(field);
            break;

        case DeviceClass::SystemControl:
            absorbSystemControlField(field);
            break;

        case DeviceClass::Unrecognised:
            // Vendor-defined collections, gamepad axes, battery reporting. The
            // field still occupied bits, but the parser has already accounted
            // for those, so there is nothing to do but ignore it.
            break;
    }
}

void InterfaceProfileBuilder::absorbMouseField(const ReportField& field) noexcept {
    if (field.usagePage == toValue(UsagePage::Button)) {
        if (field.isConstant) {
            // Padding declared straight after the buttons. Several mice write
            // three button bits and five constant ones where a byte of eight
            // buttons was intended, and report the extra buttons in those bits
            // regardless. Folding the padding in reads them; on a mouse that
            // genuinely leaves them clear, it reads zeroes and changes nothing.
            if (profile_.mouse.buttons.isPresent && field.bitOffset == bitAfterMouseButtons_) {
                profile_.mouse.buttons.bitCount =
                    static_cast<std::uint16_t>(profile_.mouse.buttons.bitCount + field.bitCount);
                bitAfterMouseButtons_ =
                    static_cast<std::uint16_t>(field.bitOffset + field.bitCount);
            }

            return;
        }

        profile_.mouse.buttons = locationOf(field);
        bitAfterMouseButtons_ = static_cast<std::uint16_t>(field.bitOffset + field.bitCount);
    } else if (field.isConstant) {
        return;
    } else if (field.usagePage == toValue(UsagePage::GenericDesktop)) {
        switch (static_cast<DesktopUsage>(field.usage)) {
            case DesktopUsage::X:
                profile_.mouse.moveX = locationOf(field);

                // An absolute pointer is a tablet or a touch screen. Only the
                // axes say so; nothing in the collection distinguishes them.
                profile_.mouse.reportsAbsolutePosition = !field.isRelative;
                break;

            case DesktopUsage::Y:
                profile_.mouse.moveY = locationOf(field);
                break;

            case DesktopUsage::Wheel:
                profile_.mouse.wheel = locationOf(field);
                break;

            default:
                return;
        }
    } else if (field.usagePage == toValue(UsagePage::Consumer) &&
               field.usage == toValue(ConsumerUsage::AcPan)) {
        profile_.mouse.pan = locationOf(field);
    } else {
        return;
    }

    profile_.mouse.isPresent = true;
    profile_.mouse.reportId = field.reportId;
    routeReport(field.reportId, ReportKind::Mouse);
}

KeyboardProfile* InterfaceProfileBuilder::keyboardForReport(std::uint8_t reportId) noexcept {
    for (KeyboardProfile& keyboard : profile_.keyboards) {
        if (keyboard.reportId == reportId) {
            return &keyboard;
        }
    }

    KeyboardProfile created;
    created.reportId = reportId;
    created.isPresent = true;

    if (!profile_.keyboards.pushBack(created)) {
        return nullptr;
    }

    return &profile_.keyboards.back();
}

void InterfaceProfileBuilder::absorbKeyboardField(const ReportField& field) noexcept {
    if (field.usagePage != toValue(UsagePage::Keyboard)) {
        // A keyboard collection may also carry LED usages and vendor items.
        // Only the keyboard page describes keys.
        return;
    }

    if (field.isConstant) {
        // The reserved byte of a boot report. It holds nothing, and the parser
        // has already accounted for the bits it occupies.
        return;
    }

    KeyboardProfile* keyboard = keyboardForReport(field.reportId);

    if (keyboard == nullptr) {
        return;
    }

    if (field.isVariable) {
        if (field.bitCount >= kKeyMatrixMinimumBits) {
            // One bit per key. The usage range maps bit position to keycode,
            // and without it the bitmap cannot be decoded at all.
            keyboard->keyMatrix = locationOf(field);
            keyboard->usesKeyMatrix = true;
            keyboard->keyMatrixFirstUsage = field.usageMinimum;
            keyboard->keyMatrixLastUsage = field.usageMaximum;
        } else if (field.bitCount <= kModifierMaximumBits &&
                   field.usageRangeCovers(toValue(KeyboardUsage::LeftControl))) {
            // The modifier byte, identified by its usage range rather than by
            // its position: not every keyboard puts it first.
            keyboard->modifiers = locationOf(field);
        }
    } else {
        // An array slot holding a keycode. A boot keyboard declares six.
        keyboard->keyArrayByteOffsets.pushBack(field.byteOffset());
    }

    routeReport(field.reportId, ReportKind::Keyboard);
}

void InterfaceProfileBuilder::absorbConsumerControlField(const ReportField& field) noexcept {
    if (field.isConstant) {
        return;
    }

    profile_.consumerControl.isPresent = true;
    profile_.consumerControl.reportId = field.reportId;

    if (field.isVariable) {
        // One bit per control, each bit named by its own usage. The mapping
        // from bit position to usage is the whole of what has to be recorded.
        if (field.bitOffset < ConsumerControlProfile::kMaxBits) {
            profile_.consumerControl.usageByBit[field.bitOffset] = field.usage;
            profile_.consumerControl.isBitmap = true;
        }
    } else {
        // An array carrying usage codes directly, which is how most keyboards
        // report media keys.
        profile_.consumerControl.isArray = true;
        profile_.consumerControl.arrayValue = locationOf(field);
    }

    routeReport(field.reportId, ReportKind::ConsumerControl);
}

void InterfaceProfileBuilder::absorbSystemControlField(const ReportField& field) noexcept {
    if (field.isConstant) {
        return;
    }

    profile_.systemControl.isPresent = true;
    profile_.systemControl.reportId = field.reportId;

    if (field.isVariable) {
        if (field.bitOffset < SystemControlProfile::kMaxBits) {
            profile_.systemControl.usageByBit[field.bitOffset] = field.usage;
            profile_.systemControl.isBitmap = true;
        }
    } else {
        profile_.systemControl.isArray = true;
        profile_.systemControl.arrayValue = locationOf(field);
    }

    routeReport(field.reportId, ReportKind::SystemControl);
}

void InterfaceProfileBuilder::routeReport(std::uint8_t reportId, ReportKind kind) noexcept {
    for (HidInterfaceProfile::ReportRouting& routing : profile_.reportRoutings) {
        if (routing.reportId == reportId) {
            // First claim wins. A report carrying both a keyboard collection
            // and something else is decoded as a keyboard, which is the reading
            // that keeps typing working.
            return;
        }
    }

    profile_.reportRoutings.pushBack(HidInterfaceProfile::ReportRouting{reportId, kind});
}

void InterfaceProfileBuilder::onDescriptorComplete() {
    // A keyboard that declared neither a modifier byte nor any key slot nor a
    // matrix carries nothing decodable, whatever its collection claimed. Drop
    // it, so that downstream code does not have to keep testing for the case.
    util::StaticVector<KeyboardProfile, HidInterfaceProfile::kMaxKeyboards> usable;

    for (const KeyboardProfile& keyboard : profile_.keyboards) {
        const bool hasSomethingToRead = keyboard.modifiers.isPresent || keyboard.usesKeyMatrix ||
                                        !keyboard.keyArrayByteOffsets.empty();

        if (hasSomethingToRead) {
            usable.pushBack(keyboard);
        }
    }

    profile_.keyboards = usable;
}

}  // namespace hidswitch::core::hid
