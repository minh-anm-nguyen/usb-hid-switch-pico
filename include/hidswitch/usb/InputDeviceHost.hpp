#pragma once

#include "hidswitch/core/hid/HidInterfaceProfile.hpp"
#include "hidswitch/core/hid/InterfaceProfileBuilder.hpp"
#include "hidswitch/core/hid/KeyboardReportDecoder.hpp"
#include "hidswitch/core/hid/PointerReportDecoder.hpp"
#include "hidswitch/core/hid/ReportDescriptorParser.hpp"
#include "hidswitch/core/input/KeyboardReport.hpp"
#include "hidswitch/hal/IStatusLight.hpp"
#include "hidswitch/util/StaticVector.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::usb {

/// What the attached keyboard and mouse are doing.
///
/// Delivered already decoded, because deciding what a keystroke means is not
/// the host layer's business. It reads the bytes, works out what they say, and
/// passes that on.
class IInputDeviceListener {
public:
    IInputDeviceListener() = default;
    IInputDeviceListener(const IInputDeviceListener&) = delete;
    IInputDeviceListener& operator=(const IInputDeviceListener&) = delete;

    virtual ~IInputDeviceListener() = default;

    /// `slot` distinguishes several keyboards on one port from each other, so
    /// that a modifier held on one and a letter typed on another combine
    /// correctly.
    virtual void onKeyboardReport(std::size_t slot,
                                  const core::input::KeyboardReport& report) = 0;

    virtual void onPointerMovement(const core::hid::PointerMovement& movement) = 0;

    virtual void onConsumerControl(std::uint16_t usage) = 0;

    virtual void onSystemControl(std::uint8_t usage) = 0;

    /// A device appeared or went away. Used to blink the light, so that
    /// plugging something in gives visible confirmation that the port works.
    virtual void onDevicePresenceChanged(bool hasKeyboard, bool hasPointer) = 0;

protected:
    IInputDeviceListener(IInputDeviceListener&&) = default;
    IInputDeviceListener& operator=(IInputDeviceListener&&) = default;
};

/// Settings that change how attached devices are treated.
struct InputDevicePolicy {
    /// Force an attached keyboard into the boot protocol: a fixed, simple
    /// layout every keyboard supports. Costs media keys and N-key rollover, and
    /// rescues devices whose descriptors cannot be read.
    bool forceKeyboardBootProtocol = false;

    /// The same for a pointer. Costs extra buttons and high-resolution
    /// scrolling.
    bool forcePointerBootProtocol = false;

    /// Accept a keyboard only on the first board and a pointer only on the
    /// second. Fixes devices that misbehave when both share a port.
    bool enforceDevicePorts = false;

    /// Which board this is, which the port rule above needs.
    bool isFirstBoard = true;
};

/// The port a keyboard or mouse plugs into.
///
/// The chip has one hardware USB controller and it is already being used to
/// pretend to be a keyboard, so this port is implemented in software on the
/// programmable IO blocks. From here that is invisible: it enumerates devices,
/// reads their report descriptors and delivers their reports like any other
/// host.
///
/// What is visible is how varied the devices are. A wireless receiver presents
/// several keyboards behind one interface; a programmable keyboard declares a
/// pointer it never uses; a gaming mouse declares a keyboard for its macro
/// keys. So each interface gets its own profile, worked out when it appears,
/// and reports are routed by what that profile says rather than by what the
/// device claimed to be.
class PicoInputDeviceHost {
public:
    /// Interfaces tracked at once.
    ///
    /// Counted across all attached devices rather than reserved per device,
    /// because the distribution is lopsided in practice: a composite keyboard
    /// alone accounts for four, and a device may present none this firmware
    /// cares about. Reserving the worst case per device would cost several
    /// times the memory to hold the same information.
    static constexpr std::size_t kMaxTrackedInterfaces = 8;

    /// Keyboards told apart from each other, matching the number of slots the
    /// keyboard state aggregator keeps.
    static constexpr std::size_t kMaxKeyboardSlots = 4;

    /// Starts the port. `policy` may be changed afterwards; it is consulted as
    /// each device appears.
    void begin(const InputDevicePolicy& policy) noexcept;

    /// Gives the stack a moment to work.
    void service() noexcept;

    static void setListener(IInputDeviceListener* listener) noexcept;

    void setPolicy(const InputDevicePolicy& policy) noexcept;

    /// Sets the lock lights on the attached keyboard, if there is one.
    [[nodiscard]] bool setKeyboardIndicators(std::uint8_t indicatorBits) noexcept;

    [[nodiscard]] bool hasKeyboard() const noexcept;

    [[nodiscard]] bool hasPointer() const noexcept;
};

/// The lock lights of whatever keyboard is attached to this board's host port.
class AttachedKeyboardIndicators final : public hal::IKeyboardIndicators {
public:
    explicit AttachedKeyboardIndicators(PicoInputDeviceHost& host) noexcept : host_(host) {}

    [[nodiscard]] bool setIndicators(unsigned char indicatorBits) noexcept override {
        return host_.setKeyboardIndicators(static_cast<std::uint8_t>(indicatorBits));
    }

private:
    PicoInputDeviceHost& host_;
};

}  // namespace hidswitch::usb
