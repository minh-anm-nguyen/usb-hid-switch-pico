#pragma once

namespace hidswitch::hal {

/// The light on the board itself.
///
/// The device's entire output. It shows which computer is selected — lit when
/// this board's one is — and blinks to confirm a hotkey that has no other
/// visible effect. On a device with no screen that is the only way to tell the
/// difference between "nothing happened" and "nothing was meant to happen".
class IStatusLight {
public:
    IStatusLight() = default;
    IStatusLight(const IStatusLight&) = delete;
    IStatusLight& operator=(const IStatusLight&) = delete;

    virtual ~IStatusLight() = default;

    virtual void setLit(bool isLit) noexcept = 0;

    [[nodiscard]] virtual bool isLit() const noexcept = 0;

    /// Turns the light over and reports its new state.
    virtual bool toggle() noexcept {
        const bool next = !isLit();
        setLit(next);
        return next;
    }

protected:
    IStatusLight(IStatusLight&&) = default;
    IStatusLight& operator=(IStatusLight&&) = default;
};

/// The lock lights on a keyboard plugged into this board.
///
/// Separate from the board's own light because it is not really an output of
/// the device: the computer decides what these should show, and the firmware
/// relays it. The one exception is the option to use the caps lock light to
/// show which computer is selected, which takes the light over entirely.
class IKeyboardIndicators {
public:
    IKeyboardIndicators() = default;
    IKeyboardIndicators(const IKeyboardIndicators&) = delete;
    IKeyboardIndicators& operator=(const IKeyboardIndicators&) = delete;

    virtual ~IKeyboardIndicators() = default;

    /// Sets the lock lights from a bit mask in the usual HID order: num lock,
    /// caps lock, scroll lock, compose, kana.
    ///
    /// Returns false when there is no keyboard attached to set them on, which
    /// is not an error — it is the normal state of the board with the mouse.
    [[nodiscard]] virtual bool setIndicators(unsigned char indicatorBits) noexcept = 0;

protected:
    IKeyboardIndicators(IKeyboardIndicators&&) = default;
    IKeyboardIndicators& operator=(IKeyboardIndicators&&) = default;
};

}  // namespace hidswitch::hal
