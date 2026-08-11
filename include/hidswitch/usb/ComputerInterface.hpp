#pragma once

#include "hidswitch/core/input/KeyboardReport.hpp"
#include "hidswitch/core/input/MouseReport.hpp"
#include "hidswitch/hal/IComputerInterface.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::usb {

/// Things the computer does that the firmware has to react to.
///
/// The USB stack delivers these as calls into plain C functions from an
/// interrupt, with no context of their own. Turning them into calls on an
/// object is what lets the rest of the firmware stay free of globals.
class IComputerEventListener {
public:
    IComputerEventListener() = default;
    IComputerEventListener(const IComputerEventListener&) = delete;
    IComputerEventListener& operator=(const IComputerEventListener&) = delete;

    virtual ~IComputerEventListener() = default;

    /// The computer has enumerated the device, or has stopped talking to it.
    virtual void onComputerConnectionChanged(bool isConnected) = 0;

    /// The computer set the keyboard lock lights.
    ///
    /// Which is how a caps lock press on one computer reaches the light on a
    /// keyboard plugged into the other board: the computer tells this board,
    /// and this board tells its peer.
    virtual void onKeyboardIndicatorsRequested(std::uint8_t indicatorBits) = 0;

    /// The configuration page sent a settings frame.
    ///
    /// Delivered raw, exactly as it arrived, because it may be addressed to the
    /// peer board rather than to this one — and forwarding is a matter of
    /// passing the same bytes on.
    virtual void onConfigurationFrameReceived(util::Span<const std::byte> frame) = 0;

protected:
    IComputerEventListener(IComputerEventListener&&) = default;
    IComputerEventListener& operator=(IComputerEventListener&&) = default;
};

/// The computer this board is plugged into.
///
/// Sending is offered rather than performed. USB delivers on the computer's
/// schedule, and a report handed over while the previous one is still in flight
/// is refused — at which point the caller leaves it at the head of its queue and
/// offers it again on the next pass. That is why every send here returns a
/// verdict instead of blocking or buffering: buffering inside this class would
/// duplicate the queue that already exists, and blocking would stall a loop
/// that also has to service the keyboard.
class PicoComputerInterface final : public hal::IComputerInterface {
public:
    /// Starts the device side of the USB stack.
    void begin() noexcept;

    /// Registers who hears about connections, lock lights and settings frames.
    ///
    /// A single listener rather than a list, and held in a file-scope pointer
    /// behind the scenes, because the stack's callbacks are free functions with
    /// nowhere to carry an object. One device, one listener; the composition
    /// root sets it once at start-up.
    static void setEventListener(IComputerEventListener* listener) noexcept;

    /// Gives the stack a moment to work. Must be called often — it is where
    /// every transfer actually happens.
    void service() noexcept;

    [[nodiscard]] bool isConnected() const noexcept override;

    [[nodiscard]] bool isSuspended() const noexcept override;

    void requestWakeUp() noexcept override;

    [[nodiscard]] bool sendKeyboardReport(
        const core::input::KeyboardReport& report) noexcept override;

    [[nodiscard]] bool sendMouseReport(const core::input::MouseReport& report) noexcept override;

    [[nodiscard]] bool sendConsumerControl(std::uint16_t usage) noexcept override;

    [[nodiscard]] bool sendSystemControl(std::uint8_t usage) noexcept override;

    [[nodiscard]] bool sendVendorReport(util::Span<const std::byte> payload) noexcept override;
};

}  // namespace hidswitch::usb
