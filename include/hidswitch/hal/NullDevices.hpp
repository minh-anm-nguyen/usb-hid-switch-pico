#pragma once

#include "hidswitch/hal/IComputerInterface.hpp"
#include "hidswitch/hal/ISerialLink.hpp"
#include "hidswitch/hal/IStatusLight.hpp"
#include "hidswitch/hal/ISystemControl.hpp"

namespace hidswitch::hal {

/// Stand-ins that accept every call and do nothing.
///
/// Not only a testing convenience. Several of these devices are genuinely
/// absent in normal operation — the board with the mouse attached has no
/// keyboard whose lock lights it could set — and the alternative to a
/// do-nothing implementation is a null pointer that every caller must remember
/// to check. One forgotten check is a crash; a do-nothing object cannot be
/// forgotten about because there is nothing to forget.

/// A light that is not there.
class NullStatusLight final : public IStatusLight {
public:
    void setLit(bool isLit) noexcept override { isLit_ = isLit; }

    [[nodiscard]] bool isLit() const noexcept override { return isLit_; }

private:
    bool isLit_ = false;
};

/// The lock lights of a keyboard that is not attached.
class NullKeyboardIndicators final : public IKeyboardIndicators {
public:
    /// Reports failure, because nothing was set. Callers treat that as the
    /// ordinary state of a board with no keyboard rather than as an error.
    [[nodiscard]] bool setIndicators(unsigned char) noexcept override { return false; }
};

/// A cable that is not connected. Sends succeed and go nowhere; nothing ever
/// arrives.
class NullSerialLink final : public ISerialLink {
public:
    [[nodiscard]] bool transmit(util::Span<const std::byte>) noexcept override { return true; }

    [[nodiscard]] bool isTransmitting() const noexcept override { return false; }

    [[nodiscard]] util::Span<const std::byte> receiveBuffer() const noexcept override { return {}; }

    [[nodiscard]] std::size_t receiveWritePosition() const noexcept override { return 0; }
};

/// A computer that is not plugged in. Every send is refused, which is what
/// keeps reports queued rather than discarded until one is.
class NullComputerInterface final : public IComputerInterface {
public:
    [[nodiscard]] bool isConnected() const noexcept override { return false; }

    [[nodiscard]] bool isSuspended() const noexcept override { return false; }

    void requestWakeUp() noexcept override {}

    [[nodiscard]] bool sendKeyboardReport(const core::input::KeyboardReport&) noexcept override {
        return false;
    }

    [[nodiscard]] bool sendMouseReport(const core::input::MouseReport&) noexcept override {
        return false;
    }

    [[nodiscard]] bool sendConsumerControl(std::uint16_t) noexcept override { return false; }

    [[nodiscard]] bool sendSystemControl(std::uint8_t) noexcept override { return false; }

    [[nodiscard]] bool sendVendorReport(util::Span<const std::byte>) noexcept override {
        return false;
    }
};

}  // namespace hidswitch::hal
