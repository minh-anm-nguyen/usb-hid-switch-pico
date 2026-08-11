#pragma once

#include "hidswitch/core/config/ConfigurationFieldRegistry.hpp"
#include "hidswitch/core/config/ConfigurationRepository.hpp"
#include "hidswitch/core/firmware/FirmwareUpdateCoordinator.hpp"
#include "hidswitch/core/hid/PointerReportDecoder.hpp"
#include "hidswitch/core/input/HotkeyRegistry.hpp"
#include "hidswitch/core/input/KeyboardStateAggregator.hpp"
#include "hidswitch/core/input/MouseMovementScaler.hpp"
#include "hidswitch/core/input/MouseReport.hpp"
#include "hidswitch/core/input/PointerPositionTracker.hpp"
#include "hidswitch/core/protocol/LinkMessageDispatcher.hpp"
#include "hidswitch/core/protocol/PacketFramer.hpp"
#include "hidswitch/core/scheduler/CooperativeScheduler.hpp"
#include "hidswitch/core/scheduler/TaskWatchdogSupervisor.hpp"
#include "hidswitch/core/screensaver/ScreensaverController.hpp"
#include "hidswitch/core/switching/DesktopSwitchStrategy.hpp"
#include "hidswitch/core/switching/ScreenSwitchArbiter.hpp"
#include "hidswitch/hal/BoardRole.hpp"
#include "hidswitch/platform/rp2/PicoDevices.hpp"
#include "hidswitch/platform/rp2/PicoFlashStorage.hpp"
#include "hidswitch/platform/rp2/PicoSerialLink.hpp"
#include "hidswitch/usb/ComputerInterface.hpp"
#include "hidswitch/usb/InputDeviceHost.hpp"
#include "hidswitch/util/SpscQueue.hpp"

#include <cstdint>

namespace hidswitch::app {

/// Everything the device is, wired together.
///
/// This is the only place in the firmware where concrete types meet. Every
/// other class names the interfaces it needs and is handed them; here they are
/// created, connected and given a lifetime. The consequence is that the whole
/// of the behaviour above the hardware can be assembled differently — with
/// stand-ins, in a test — without any of it knowing.
///
/// It is also the only object that outlives everything: it is constructed once,
/// in static storage, and the two cores' loops run inside it until the power
/// goes off.
class DeviceRuntime final : public usb::IComputerEventListener, public usb::IInputDeviceListener {
public:
    /// Depth of the queues carrying reports towards the computer.
    ///
    /// Generous, because the cost of one being full is a lost keystroke while
    /// the cost of the memory is a few hundred bytes on a part with a quarter of
    /// a megabyte. Pointer reports arrive fastest and get the most room.
    static constexpr std::size_t kKeyboardQueueDepth = 32;
    static constexpr std::size_t kPointerQueueDepth = 128;
    static constexpr std::size_t kAuxiliaryQueueDepth = 16;
    static constexpr std::size_t kLinkQueueDepth = 64;

    DeviceRuntime();

    /// Brings the device up and runs the first core's loop. Does not return.
    [[noreturn]] void run();

    /// The second core's loop. Called by the entry point that core starts at.
    [[noreturn]] void runSecondCore();

    /// The one instance, for the entry points that the hardware calls into and
    /// that cannot be given an argument.
    [[nodiscard]] static DeviceRuntime& instance() noexcept;

private:
    // ---- Tasks, one per line in the schedules built during start-up --------

    void serviceComputerPort();
    void serviceInputPort();
    void feedWatchdog();
    void drainKeyboardQueue();
    void drainPointerQueue();
    void drainAuxiliaryQueue();
    void drainLinkQueue();
    void receiveLinkPackets();
    void updateStatusLight();
    void updateScreensaver();
    void advanceFirmwareTransfer();
    void emitHeartbeat();

    // ---- Events from the computer -----------------------------------------

    void onComputerConnectionChanged(bool isConnected) override;
    void onKeyboardIndicatorsRequested(std::uint8_t indicatorBits) override;
    void onConfigurationFrameReceived(util::Span<const std::byte> frame) override;

    // ---- Events from the attached keyboard and mouse -----------------------

    void onKeyboardReport(std::size_t slot, const core::input::KeyboardReport& report) override;
    void onPointerMovement(const core::hid::PointerMovement& movement) override;
    void onConsumerControl(std::uint16_t usage) override;
    void onSystemControl(std::uint8_t usage) override;
    void onDevicePresenceChanged(bool hasKeyboard, bool hasPointer) override;

    // ---- Messages from the other board -------------------------------------

    void onPeerKeyboardReport(const core::protocol::LinkPacket& packet);
    void onPeerPointerReport(const core::protocol::LinkPacket& packet);
    void onPeerConsumerControl(const core::protocol::LinkPacket& packet);
    void onPeerSystemControl(const core::protocol::LinkPacket& packet);
    void onPeerSelectedOutput(const core::protocol::LinkPacket& packet);
    void onPeerKeyboardIndicators(const core::protocol::LinkPacket& packet);
    void onPeerSwitchLock(const core::protocol::LinkPacket& packet);
    void onPeerGamingMode(const core::protocol::LinkPacket& packet);
    void onPeerPrecisionMode(const core::protocol::LinkPacket& packet);
    void onPeerScreensaverMode(const core::protocol::LinkPacket& packet);
    void onPeerScreenBorders(const core::protocol::LinkPacket& packet);
    void onPeerFlashLight(const core::protocol::LinkPacket& packet);
    void onPeerHeartbeat(const core::protocol::LinkPacket& packet);
    void onPeerFirmwareRequest(const core::protocol::LinkPacket& packet);
    void onPeerFirmwareResponse(const core::protocol::LinkPacket& packet);
    void onPeerEnterBootloader(const core::protocol::LinkPacket& packet);
    void onPeerWipeConfiguration(const core::protocol::LinkPacket& packet);
    void onPeerSaveConfiguration(const core::protocol::LinkPacket& packet);
    void onPeerRestart(const core::protocol::LinkPacket& packet);
    void onPeerReadSetting(const core::protocol::LinkPacket& packet);
    void onPeerWriteSetting(const core::protocol::LinkPacket& packet);
    void onPeerReadAllSettings(const core::protocol::LinkPacket& packet);
    void onPeerProxiedMessage(const core::protocol::LinkPacket& packet);

    // ---- Hotkey actions ----------------------------------------------------

    void toggleSelectedOutput();
    void togglePrecisionMode();
    void toggleSwitchLock();
    void toggleGamingMode();
    void lockBothComputers();
    void calibrateScreenBorder();
    void wipeConfiguration();
    void enterConfigurationMode();
    void enterBootloaderHere();
    void enterBootloaderOnPeer();
    void enableBouncingScreensaver();
    void enableTwitchingScreensaver();
    void disableScreensaver();

    // ---- Assembly ----------------------------------------------------------

    void registerHotkeys();
    void registerLinkHandlers();
    void buildSchedules();

    // ---- Helpers -----------------------------------------------------------

    [[nodiscard]] bool isDrivingSelectedComputer() const noexcept;
    [[nodiscard]] core::config::OutputSettings& settingsForThisBoard() noexcept;
    [[nodiscard]] core::config::OutputSettings& settingsForSelectedOutput() noexcept;

    void sendToPeer(const core::protocol::LinkPacket& packet) noexcept;
    void selectOutput(std::uint8_t output, bool tellPeer) noexcept;
    void releaseEverything() noexcept;
    void emitPointerReport(const core::input::MouseReport& report) noexcept;
    void emitKeyboardReport(const core::input::KeyboardReport& report) noexcept;
    void applyScreenSwitch(core::input::ScreenEdge edge) noexcept;
    void refreshIndicators() noexcept;
    void blinkStatusLight(int transitions) noexcept;
    void noteActivity() noexcept;

    // ---- Hardware ----------------------------------------------------------

    platform::rp2::PicoSystemClock clock_;
    platform::rp2::PicoStatusLight statusLight_;
    platform::rp2::PicoWatchdogTimer watchdog_;
    platform::rp2::PicoSystemController systemController_;
    platform::rp2::PicoBoardRoleDetector roleDetector_;
    platform::rp2::PicoSerialLink serialLink_;
    platform::rp2::PicoSettingsStore settingsStore_;
    platform::rp2::PicoFirmwareImageStore firmwareStore_;

    usb::PicoComputerInterface computer_;
    usb::PicoInputDeviceHost inputHost_;

    // ---- Decisions ---------------------------------------------------------

    core::config::ConfigurationRepository configuration_;
    core::config::RuntimeStatus status_;

    core::input::KeyboardStateAggregator keyboards_;
    core::input::HotkeyRegistry hotkeys_;
    core::input::PointerPositionTracker pointer_;
    core::switching::DesktopSwitchStrategySelector desktopStrategies_;
    core::screensaver::ScreensaverController screensaver_;
    core::firmware::FirmwareUpdateCoordinator firmwareTransfer_;

    core::protocol::PacketFramer framer_;
    core::protocol::LinkMessageDispatcher peerDispatcher_;
    core::protocol::LinkMessageDispatcher computerDispatcher_;

    core::scheduler::TaskWatchdogSupervisor watchdogSupervisor_;
    core::scheduler::CooperativeScheduler<8> firstCoreTasks_;
    core::scheduler::CooperativeScheduler<8> secondCoreTasks_;

    // ---- Queues ------------------------------------------------------------

    util::SpscQueue<core::input::KeyboardReport, kKeyboardQueueDepth> keyboardQueue_;
    util::SpscQueue<core::input::MouseReport, kPointerQueueDepth> pointerQueue_;
    util::SpscQueue<std::uint32_t, kAuxiliaryQueueDepth> auxiliaryQueue_;
    util::SpscQueue<core::protocol::LinkPacket, kLinkQueueDepth> linkQueue_;

    // ---- State -------------------------------------------------------------

    hal::BoardRole boardRole_ = hal::BoardRole::First;
    std::uint8_t selectedOutput_ = 0;

    bool switchLocked_ = false;
    bool gamingMode_ = false;
    bool precisionMode_ = false;
    bool usingRelativePointer_ = false;
    bool configurationMode_ = false;
    bool computerConnected_ = false;
    bool keyboardAttached_ = false;
    bool pointerAttached_ = false;

    /// Lock light state the computer asked for, one per computer, so that
    /// switching restores what the newly selected one had set.
    std::array<std::uint8_t, core::config::DeviceConfiguration::kOutputCount> requestedIndicators_{};

    /// When each computer last saw real input, for the screensaver.
    std::array<util::Microseconds, core::config::DeviceConfiguration::kOutputCount> lastActivity_{};

    /// Remaining light transitions, and when the last one happened.
    int blinksRemaining_ = 0;
    util::Microseconds lastBlink_;

    /// When configuration mode gives up and restarts into normal operation.
    util::Microseconds configurationModeDeadline_;

    /// The instant this pass of the loop is working from.
    util::Microseconds now_;
};

}  // namespace hidswitch::app
