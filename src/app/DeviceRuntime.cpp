#include "hidswitch/app/DeviceRuntime.hpp"

#include "hidswitch/core/input/Keycode.hpp"
#include "hidswitch/platform/FirmwareMetadata.hpp"
#include "hidswitch/usb/UsbDescriptors.hpp"

#include <pico/multicore.h>

namespace hidswitch::app {

using core::config::DeviceConfiguration;
using core::config::OutputSettings;
using core::config::ScreensaverMode;
using core::input::Keycode;
using core::input::KeyboardModifier;
using core::input::KeyboardReport;
using core::input::MouseReport;
using core::input::ScreenEdge;
using core::protocol::LinkMessageType;
using core::protocol::LinkPacket;
using core::protocol::MessageAdmissionPolicy;
using hal::BoardRole;
using util::microseconds;
using util::Microseconds;
using util::milliseconds;
using util::seconds;

namespace {

/// Left in the registers that survive a restart, to ask the firmware that comes
/// up next to present itself as a configuration device.
constexpr std::uint32_t kEnterConfigurationNote = 0xC0'4F'4E'46;

/// How long configuration mode lasts before the device restarts into normal
/// operation. Long enough to change settings unhurried, short enough that a
/// device left in it recovers by itself rather than sitting there with an extra
/// disk drive attached.
constexpr Microseconds kConfigurationModeTimeout = seconds(300);

/// How long the second core may go unheard from before the device is reset.
/// Well under the watchdog's own timeout, so the decision is made deliberately
/// rather than by running out of time.
constexpr Microseconds kSecondCoreSilenceLimit = milliseconds(200);
constexpr Microseconds kWatchdogTimeout = milliseconds(500);

/// Light transitions used to acknowledge a hotkey: off, on, off, on, off. An
/// odd number so the light ends where it started whatever state it was in.
constexpr int kAcknowledgementBlinks = 5;
constexpr Microseconds kBlinkInterval = milliseconds(80);

/// How the auxiliary queue tells its two kinds of message apart.
constexpr std::uint32_t kConsumerControlTag = 0x0100'0000;
constexpr std::uint32_t kSystemControlTag = 0x0200'0000;

/// The entry point the second core starts at. It takes no argument, which is
/// why the runtime has to be reachable without one.
void secondCoreEntryPoint() {
    DeviceRuntime::instance().runSecondCore();
}

}  // namespace

DeviceRuntime& DeviceRuntime::instance() noexcept {
    // Constructed on first use and never destroyed, which is exactly the
    // lifetime wanted: it comes into being before either loop starts and
    // outlives everything.
    static DeviceRuntime runtime;
    return runtime;
}

DeviceRuntime::DeviceRuntime()
    : configuration_(settingsStore_),
      firmwareTransfer_(firmwareStore_),
      peerDispatcher_(MessageAdmissionPolicy::forPeerBoard()),
      computerDispatcher_(MessageAdmissionPolicy::forConfigurationEndpoint()),
      watchdogSupervisor_(kSecondCoreSilenceLimit) {}

void DeviceRuntime::run() {
    // The PIO USB implementation derives its bit timing from the system clock,
    // so the clock is set before anything touches a peripheral.
    platform::rp2::configureSystemClock();

    // Read before the USB stack starts, because it decides what shape the
    // device presents and a computer only asks once.
    configurationMode_ = systemController_.takeRestartNote() == kEnterConfigurationNote;
    usb::selectPersonality(configurationMode_ ? usb::DevicePersonality::Configuration
                                              : usb::DevicePersonality::Normal);

    configurationModeDeadline_ = clock_.now() + kConfigurationModeTimeout;

    configuration_.load();

    boardRole_ = roleDetector_.detectRole();
    serialLink_.begin(boardRole_);
    framer_ = core::protocol::PacketFramer{serialLink_.receiveBuffer()};
    framer_.resynchronise(serialLink_.receiveWritePosition());

    const platform::FirmwareMetadata metadata = platform::runningFirmwareMetadata();
    status_.firmwareVersion =
        metadata.isPresent() ? static_cast<std::uint16_t>(metadata.version) : 0;
    status_.firmwareChecksum = metadata.isPresent() ? metadata.checksum : 0;

    registerHotkeys();
    registerLinkHandlers();
    buildSchedules();

    usb::PicoComputerInterface::setEventListener(this);
    usb::PicoInputDeviceHost::setListener(this);

    // The second core is started before the USB stack, so that its first pass
    // through the watchdog supervisor happens before the watchdog is armed.
    multicore_reset_core1();
    multicore_launch_core1(secondCoreEntryPoint);

    computer_.begin();

    usb::InputDevicePolicy policy;
    policy.forceKeyboardBootProtocol = configuration_.current().forceKeyboardBootProtocol != 0;
    policy.forcePointerBootProtocol = configuration_.current().forceMouseBootProtocol != 0;
    policy.enforceDevicePorts = configuration_.current().enforceDevicePorts != 0;
    policy.isFirstBoard = boardRole_ == BoardRole::First;
    inputHost_.begin(policy);

    // The first board owns the computer that is selected at power-on, so that
    // two boards coming up together agree without having to negotiate.
    selectOutput(0, true);

    watchdogSupervisor_.recordActivity(clock_.now());
    watchdog_.start(kWatchdogTimeout);

    while (true) {
        now_ = clock_.now();
        firstCoreTasks_.runDueTasks(now_);
    }
}

void DeviceRuntime::runSecondCore() {
    while (true) {
        const Microseconds now = clock_.now();

        // Recorded first, so the other core sees this pass beginning rather
        // than ending. A pass that starts and then takes a long time is still
        // a live core.
        watchdogSupervisor_.recordActivity(now);

        secondCoreTasks_.runDueTasks(now);
    }
}

void DeviceRuntime::buildSchedules() {
    using namespace hidswitch::util;

    // The order within each schedule is the only priority mechanism there is,
    // so the stacks that have deadlines go first.

    firstCoreTasks_.add<&DeviceRuntime::serviceComputerPort>("computer-port", kRunEveryPass, *this);
    firstCoreTasks_.add<&DeviceRuntime::drainKeyboardQueue>("keyboard-out",
                                                            intervalFromHertz(2000), *this);
    firstCoreTasks_.add<&DeviceRuntime::drainPointerQueue>("pointer-out", intervalFromHertz(2000),
                                                           *this);
    firstCoreTasks_.add<&DeviceRuntime::drainAuxiliaryQueue>("auxiliary-out",
                                                             intervalFromHertz(1000), *this);
    firstCoreTasks_.add<&DeviceRuntime::drainLinkQueue>("link-out", kRunEveryPass, *this);
    firstCoreTasks_.add<&DeviceRuntime::feedWatchdog>("watchdog", intervalFromHertz(30), *this);

    secondCoreTasks_.add<&DeviceRuntime::serviceInputPort>("input-port", kRunEveryPass, *this);
    secondCoreTasks_.add<&DeviceRuntime::receiveLinkPackets>("link-in", kRunEveryPass, *this);
    secondCoreTasks_.add<&DeviceRuntime::advanceFirmwareTransfer>("firmware-transfer",
                                                                  intervalFromHertz(4000), *this);
    secondCoreTasks_.add<&DeviceRuntime::updateScreensaver>("screensaver", intervalFromHertz(200),
                                                            *this);
    secondCoreTasks_.add<&DeviceRuntime::updateStatusLight>("status-light", intervalFromHertz(30),
                                                            *this);
    secondCoreTasks_.add<&DeviceRuntime::emitHeartbeat>("heartbeat", intervalFromHertz(1), *this);
}

// ---------------------------------------------------------------------------
//  Tasks
// ---------------------------------------------------------------------------

void DeviceRuntime::serviceComputerPort() {
    computer_.service();
}

void DeviceRuntime::serviceInputPort() {
    inputHost_.service();
}

void DeviceRuntime::feedWatchdog() {
    if (configurationMode_ && now_ > configurationModeDeadline_) {
        // Configuration mode has run its course. Letting the watchdog expire is
        // how the device restarts, and it comes back in normal operation
        // because the note was consumed when it was read.
        watchdogSupervisor_.requestReboot();
    }

    if (watchdogSupervisor_.shouldFeedWatchdog(now_)) {
        watchdog_.feed();
    }
}

void DeviceRuntime::drainKeyboardQueue() {
    KeyboardReport report;

    if (!keyboardQueue_.tryPeek(report)) {
        return;
    }

    if (!computerConnected_) {
        return;
    }

    if (computer_.isSuspended()) {
        // A keystroke on a sleeping computer is meant to wake it, so the report
        // stays queued and the computer is asked to come back first.
        computer_.requestWakeUp();
        return;
    }

    // Dropped from the queue only once the computer has taken it. A computer
    // that is busy must not cost a keystroke.
    if (computer_.sendKeyboardReport(report)) {
        static_cast<void>(keyboardQueue_.tryPop());
    }
}

void DeviceRuntime::drainPointerQueue() {
    MouseReport report;

    if (!pointerQueue_.tryPeek(report)) {
        return;
    }

    if (!computerConnected_) {
        return;
    }

    if (computer_.isSuspended()) {
        computer_.requestWakeUp();
        return;
    }

    if (computer_.sendMouseReport(report)) {
        static_cast<void>(pointerQueue_.tryPop());
    }
}

void DeviceRuntime::drainAuxiliaryQueue() {
    std::uint32_t tagged = 0;

    if (!auxiliaryQueue_.tryPeek(tagged) || !computerConnected_) {
        return;
    }

    const bool sent = (tagged & kSystemControlTag) != 0
                          ? computer_.sendSystemControl(static_cast<std::uint8_t>(tagged & 0xFFU))
                          : computer_.sendConsumerControl(static_cast<std::uint16_t>(tagged & 0xFFFFU));

    if (sent) {
        static_cast<void>(auxiliaryQueue_.tryPop());
    }
}

void DeviceRuntime::drainLinkQueue() {
    LinkPacket packet;

    if (!linkQueue_.tryPeek(packet)) {
        return;
    }

    // Refused while the previous frame is still going out, which is why the
    // packet is only dropped once it has actually been handed over.
    if (serialLink_.isTransmitting()) {
        return;
    }

    const auto frame = core::protocol::PacketCodec::encode(packet);

    if (serialLink_.transmit(util::Span<const std::byte>(frame))) {
        static_cast<void>(linkQueue_.tryPop());
    }
}

void DeviceRuntime::receiveLinkPackets() {
    const std::size_t writePosition = serialLink_.receiveWritePosition();

    // Several may have arrived since the last pass; taking them all now keeps
    // the ring from filling while input is being generated quickly.
    for (int taken = 0; taken < 8; ++taken) {
        const auto packet = framer_.nextPacket(writePosition);

        if (!packet.has_value()) {
            return;
        }

        static_cast<void>(peerDispatcher_.dispatch(*packet));
    }
}

void DeviceRuntime::updateStatusLight() {
    const Microseconds now = clock_.now();

    if (configurationMode_ && blinksRemaining_ == 0) {
        // Kept blinking for as long as configuration mode lasts, since the
        // device is behaving unusually and nothing else says so.
        blinksRemaining_ = kAcknowledgementBlinks;
    }

    if (blinksRemaining_ == 0) {
        return;
    }

    if (now - lastBlink_ < kBlinkInterval) {
        return;
    }

    static_cast<void>(statusLight_.toggle());
    lastBlink_ = now;
    --blinksRemaining_;

    if (blinksRemaining_ == 0) {
        // Restored rather than left wherever the blinking stopped, so the light
        // goes back to showing which computer is selected.
        statusLight_.setLit(isDrivingSelectedComputer());
    }
}

void DeviceRuntime::updateScreensaver() {
    const OutputSettings& settings = settingsForThisBoard();

    core::screensaver::ScreensaverController::Conditions conditions;
    conditions.computerIsSelected = isDrivingSelectedComputer();
    conditions.computerIsListening = computerConnected_ && !computer_.isSuspended();

    const auto movement =
        screensaver_.update(settings.screensaver, clock_.now(),
                            lastActivity_[hal::toIndex(boardRole_)], conditions);

    if (movement.has_value()) {
        static_cast<void>(pointerQueue_.tryPush(*movement));
    }
}

void DeviceRuntime::advanceFirmwareTransfer() {
    const auto request = firmwareTransfer_.nextRequest();

    if (request.has_value()) {
        sendToPeer(*request);
    }

    if (firmwareTransfer_.state() == core::firmware::FirmwareUpdateCoordinator::State::Completed) {
        // The new image is in place. Restarting is the only way to run it, and
        // letting the watchdog do it keeps every restart on one path.
        watchdogSupervisor_.requestReboot();
    }
}

void DeviceRuntime::emitHeartbeat() {
    LinkPacket packet(LinkMessageType::Heartbeat);
    packet.writeAt<std::uint16_t>(0, status_.firmwareVersion);
    packet.writeAt<std::uint16_t>(4, selectedOutput_);

    sendToPeer(packet);
}

// ---------------------------------------------------------------------------
//  Helpers
// ---------------------------------------------------------------------------

bool DeviceRuntime::isDrivingSelectedComputer() const noexcept {
    return selectedOutput_ == static_cast<std::uint8_t>(hal::toIndex(boardRole_));
}

OutputSettings& DeviceRuntime::settingsForThisBoard() noexcept {
    return configuration_.mutableCurrent().outputs[hal::toIndex(boardRole_)];
}

OutputSettings& DeviceRuntime::settingsForSelectedOutput() noexcept {
    return configuration_.mutableCurrent().outputs[selectedOutput_];
}

void DeviceRuntime::sendToPeer(const LinkPacket& packet) noexcept {
    // A full queue means the link is not keeping up. Dropping the newest packet
    // is the least harmful choice available: the ones already queued are older
    // and more likely to be input that has been waiting.
    static_cast<void>(linkQueue_.tryPush(packet));
}

void DeviceRuntime::selectOutput(std::uint8_t output, bool tellPeer) noexcept {
    selectedOutput_ = output;
    status_.activeOutput = output;

    if (tellPeer) {
        sendToPeer(LinkPacket::ofByte(LinkMessageType::SelectOutput, static_cast<std::byte>(output)));
    }

    // A key held while control moves would stay held on the computer being
    // left, which for a modifier is indistinguishable from a broken keyboard.
    releaseEverything();

    statusLight_.setLit(isDrivingSelectedComputer());
    refreshIndicators();
}

void DeviceRuntime::releaseEverything() noexcept {
    keyboards_.releaseAll();

    if (computerConnected_) {
        static_cast<void>(keyboardQueue_.tryPush(KeyboardReport{}));
    }
}

void DeviceRuntime::emitKeyboardReport(const KeyboardReport& report) noexcept {
    if (isDrivingSelectedComputer()) {
        static_cast<void>(keyboardQueue_.tryPush(report));
        noteActivity();
        return;
    }

    sendToPeer(LinkPacket::ofObject(LinkMessageType::KeyboardReport, report));
}

void DeviceRuntime::emitPointerReport(const MouseReport& report) noexcept {
    if (isDrivingSelectedComputer()) {
        static_cast<void>(pointerQueue_.tryPush(report));
        noteActivity();
        return;
    }

    sendToPeer(LinkPacket::ofBytes(LinkMessageType::MouseReport, report.wireBytes()));
}

void DeviceRuntime::refreshIndicators() noexcept {
    if (!keyboardAttached_) {
        return;
    }

    std::uint8_t bits = requestedIndicators_[selectedOutput_];

    if (configuration_.current().useCapsLockAsOutputIndicator != 0) {
        // The caps lock light is taken over entirely to show which computer is
        // selected, which is only worth doing for someone who does not use it
        // for its own purpose.
        constexpr std::uint8_t kCapsLockBit = 0x02;
        bits = static_cast<std::uint8_t>(bits & ~kCapsLockBit);

        if (selectedOutput_ != 0) {
            bits = static_cast<std::uint8_t>(bits | kCapsLockBit);
        }
    }

    static_cast<void>(inputHost_.setKeyboardIndicators(bits));
}

void DeviceRuntime::blinkStatusLight(int transitions) noexcept {
    blinksRemaining_ = transitions;
    lastBlink_ = Microseconds{};
}

void DeviceRuntime::noteActivity() noexcept {
    lastActivity_[hal::toIndex(boardRole_)] = clock_.now();
}

void DeviceRuntime::applyScreenSwitch(ScreenEdge edge) noexcept {
    core::switching::ScreenSwitchArbiter::Conditions conditions;
    conditions.switchingLocked = switchLocked_;
    conditions.gamingMode = gamingMode_;
    conditions.mouseButtonHeld = status_.heldMouseButtons != 0;

    OutputSettings& settings = settingsForSelectedOutput();
    const auto layout = core::config::toScreenLayout(settings);
    const auto decision = core::switching::ScreenSwitchArbiter::decide(layout, edge, conditions);

    switch (decision.kind) {
        case core::switching::SwitchDecision::Kind::Stay:
            return;

        case core::switching::SwitchDecision::Kind::ChangeVirtualDesktop: {
            const auto& strategy = desktopStrategies_.forOperatingSystem(layout.operatingSystem);
            const auto plan = strategy.planSwitch(edge, decision.targetScreenIndex,
                                                  static_cast<std::uint8_t>(status_.heldMouseButtons));

            for (const MouseReport& report : plan.reports) {
                emitPointerReport(report);
            }

            usingRelativePointer_ = plan.useRelativePointer;
            status_.relativePointerActive = plan.useRelativePointer ? 1 : 0;
            settings.activeScreenIndex = decision.targetScreenIndex;
            pointer_.placeOnEdge(plan.entryEdge);
            return;
        }

        case core::switching::SwitchDecision::Kind::ChangeComputer: {
            // Parked out of the way on the computer being left, so the pointer
            // is not left hovering over something on a screen nobody is
            // looking at.
            const auto park = static_cast<core::switching::MouseParkPosition>(settings.parkPosition);
            core::input::ScreenPosition parked = pointer_.position();

            if (park == core::switching::MouseParkPosition::Top) {
                parked.y = core::input::kMinimumScreenCoordinate;
            } else if (park == core::switching::MouseParkPosition::Bottom) {
                parked.y = core::input::kMaximumScreenCoordinate;
            }

            parked.x = core::input::kMaximumScreenCoordinate;
            emitPointerReport(MouseReport::atPosition(parked));

            const std::uint8_t nextOutput = selectedOutput_ == 0 ? 1 : 0;
            const OutputSettings& destination = configuration_.current().outputs[nextOutput];

            const auto height = core::switching::mapHeightBetweenScreens(
                pointer_.position().y, layout.border,
                core::switching::ScreenBorder{destination.borderTop, destination.borderBottom});

            selectOutput(nextOutput, true);

            // Entering on the side it was pushed towards keeps the movement
            // looking continuous across the two screens.
            pointer_.setPosition({edge == ScreenEdge::Left ? core::input::kMaximumScreenCoordinate
                                                           : core::input::kMinimumScreenCoordinate,
                                  height});
            return;
        }
    }
}

}  // namespace hidswitch::app
