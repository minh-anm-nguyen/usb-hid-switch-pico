#pragma once

// Stand-ins for the hardware, used by every test that drives something above
// the hardware abstraction layer.
//
// Between them these are shorter than a single one of the real implementations,
// which is the practical argument for the interfaces existing at all: the whole
// of the firmware above them can be exercised without a device, a cable or a
// computer to plug into.

#include "hidswitch/hal/BoardRole.hpp"
#include "hidswitch/hal/IComputerInterface.hpp"
#include "hidswitch/hal/ISerialLink.hpp"
#include "hidswitch/hal/IStatusLight.hpp"
#include "hidswitch/hal/ISystemClock.hpp"
#include "hidswitch/hal/ISystemControl.hpp"
#include "hidswitch/util/Span.hpp"
#include "hidswitch/util/Time.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hidswitch::testing {

/// A clock the test moves by hand.
class FakeSystemClock final : public hal::ISystemClock {
public:
    [[nodiscard]] util::Microseconds now() const noexcept override { return current; }

    void advanceBy(util::Microseconds amount) { current += amount; }

    util::Microseconds current;
};

/// A light that remembers what it was told and how often.
class FakeStatusLight final : public hal::IStatusLight {
public:
    void setLit(bool lit) noexcept override {
        if (lit != isLit_) {
            ++changeCount;
        }

        isLit_ = lit;
    }

    [[nodiscard]] bool isLit() const noexcept override { return isLit_; }

    int changeCount = 0;

private:
    bool isLit_ = false;
};

/// Keyboard lock lights that may or may not be there.
class FakeKeyboardIndicators final : public hal::IKeyboardIndicators {
public:
    [[nodiscard]] bool setIndicators(unsigned char bits) noexcept override {
        ++callCount;

        if (!isKeyboardAttached) {
            return false;
        }

        lastBits = bits;
        return true;
    }

    bool isKeyboardAttached = true;
    unsigned char lastBits = 0;
    int callCount = 0;
};

/// A cable that records what was sent and can be fed what should arrive.
class FakeSerialLink final : public hal::ISerialLink {
public:
    static constexpr std::size_t kReceiveCapacity = 256;

    [[nodiscard]] bool transmit(util::Span<const std::byte> frame) noexcept override {
        if (isBusy) {
            return false;
        }

        transmitted.emplace_back(frame.begin(), frame.end());
        return true;
    }

    [[nodiscard]] bool isTransmitting() const noexcept override { return isBusy; }

    [[nodiscard]] util::Span<const std::byte> receiveBuffer() const noexcept override {
        return util::Span<const std::byte>(receiveStorage.data(), receiveStorage.size());
    }

    [[nodiscard]] std::size_t receiveWritePosition() const noexcept override {
        return writePosition;
    }

    /// Delivers bytes as the other board would.
    void deliver(util::Span<const std::byte> bytes) {
        for (const std::byte value : bytes) {
            receiveStorage[writePosition] = value;
            writePosition = (writePosition + 1) % kReceiveCapacity;
        }
    }

    std::vector<std::vector<std::byte>> transmitted;
    std::array<std::byte, kReceiveCapacity> receiveStorage{};
    std::size_t writePosition = 0;
    bool isBusy = false;
};

/// A computer that records what it was sent and can refuse to take more.
class FakeComputerInterface final : public hal::IComputerInterface {
public:
    [[nodiscard]] bool isConnected() const noexcept override { return connected; }

    [[nodiscard]] bool isSuspended() const noexcept override { return suspended; }

    void requestWakeUp() noexcept override { ++wakeUpRequests; }

    [[nodiscard]] bool sendKeyboardReport(
        const core::input::KeyboardReport& report) noexcept override {
        if (!acceptsReports) {
            return false;
        }

        keyboardReports.push_back(report);
        return true;
    }

    [[nodiscard]] bool sendMouseReport(const core::input::MouseReport& report) noexcept override {
        if (!acceptsReports) {
            return false;
        }

        mouseReports.push_back(report);
        return true;
    }

    [[nodiscard]] bool sendConsumerControl(std::uint16_t usage) noexcept override {
        if (!acceptsReports) {
            return false;
        }

        consumerUsages.push_back(usage);
        return true;
    }

    [[nodiscard]] bool sendSystemControl(std::uint8_t usage) noexcept override {
        if (!acceptsReports) {
            return false;
        }

        systemUsages.push_back(usage);
        return true;
    }

    [[nodiscard]] bool sendVendorReport(util::Span<const std::byte> payload) noexcept override {
        if (!acceptsReports) {
            return false;
        }

        vendorReports.emplace_back(payload.begin(), payload.end());
        return true;
    }

    std::vector<core::input::KeyboardReport> keyboardReports;
    std::vector<core::input::MouseReport> mouseReports;
    std::vector<std::uint16_t> consumerUsages;
    std::vector<std::uint8_t> systemUsages;
    std::vector<std::vector<std::byte>> vendorReports;

    bool connected = true;
    bool suspended = false;
    bool acceptsReports = true;
    int wakeUpRequests = 0;
};

/// A watchdog that counts feedings instead of resetting anything.
class FakeWatchdogTimer final : public hal::IWatchdogTimer {
public:
    void start(util::Microseconds timeout) noexcept override {
        isStarted = true;
        configuredTimeout = timeout;
    }

    void feed() noexcept override { ++feedCount; }

    bool isStarted = false;
    util::Microseconds configuredTimeout;
    int feedCount = 0;
};

/// A system controller that records what it was asked to do.
class FakeSystemController final : public hal::ISystemController {
public:
    void restart() noexcept override { ++restartCount; }

    void restartIntoBootloader() noexcept override { ++bootloaderRestartCount; }

    void leaveRestartNote(std::uint32_t note) noexcept override { pendingNote = note; }

    [[nodiscard]] std::uint32_t takeRestartNote() noexcept override {
        const std::uint32_t note = pendingNote;
        pendingNote = 0;
        return note;
    }

    int restartCount = 0;
    int bootloaderRestartCount = 0;
    std::uint32_t pendingNote = 0;
};

/// A board that says whichever role the test asked for.
class FakeBoardRoleDetector final : public hal::IBoardRoleDetector {
public:
    explicit FakeBoardRoleDetector(hal::BoardRole role) : role_(role) {}

    [[nodiscard]] hal::BoardRole detectRole() override {
        ++detectCount;
        return role_;
    }

    int detectCount = 0;

private:
    hal::BoardRole role_;
};

}  // namespace hidswitch::testing
