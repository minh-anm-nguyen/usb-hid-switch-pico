#pragma once

#include "hidswitch/core/input/KeyboardReport.hpp"
#include "hidswitch/core/input/MouseReport.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>

namespace hidswitch::hal {

/// The computer this board is plugged into, as it sees this device: a keyboard,
/// a pointer, and a set of media keys.
///
/// Every send can refuse. USB delivers on the host's schedule, not the
/// device's, and a report offered while the previous one is still in flight has
/// to wait. Refusing rather than blocking is what lets the caller keep the
/// report at the head of its queue and offer it again on the next pass, so
/// nothing is lost and nothing stalls the loop.
class IComputerInterface {
public:
    IComputerInterface() = default;
    IComputerInterface(const IComputerInterface&) = delete;
    IComputerInterface& operator=(const IComputerInterface&) = delete;

    virtual ~IComputerInterface() = default;

    /// True when the computer has enumerated the device and is listening.
    [[nodiscard]] virtual bool isConnected() const noexcept = 0;

    /// True when the computer has suspended the bus. Reports sent now go
    /// nowhere; the device has to ask to be woken first.
    [[nodiscard]] virtual bool isSuspended() const noexcept = 0;

    /// Asks a suspended computer to wake up, which is what a keypress on a
    /// sleeping machine is supposed to do.
    virtual void requestWakeUp() noexcept = 0;

    [[nodiscard]] virtual bool sendKeyboardReport(
        const core::input::KeyboardReport& report) noexcept = 0;

    [[nodiscard]] virtual bool sendMouseReport(const core::input::MouseReport& report) noexcept = 0;

    /// Media and browser keys, as a usage code.
    [[nodiscard]] virtual bool sendConsumerControl(std::uint16_t usage) noexcept = 0;

    /// Power keys: sleep, wake, shut down.
    [[nodiscard]] virtual bool sendSystemControl(std::uint8_t usage) noexcept = 0;

    /// Sends a raw report on the vendor interface, which is how the
    /// configuration page is answered.
    [[nodiscard]] virtual bool sendVendorReport(util::Span<const std::byte> payload) noexcept = 0;

protected:
    IComputerInterface(IComputerInterface&&) = default;
    IComputerInterface& operator=(IComputerInterface&&) = default;
};

}  // namespace hidswitch::hal
