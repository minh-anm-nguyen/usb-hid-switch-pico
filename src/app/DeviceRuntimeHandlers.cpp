// What the runtime does when something happens: a report from an attached
// device, a message from the peer board, a request from the computer, a hotkey.
//
// Kept apart from the assembly and the scheduled tasks because it reads as a
// list rather than as a structure — one short answer per event — and because
// the two halves change for different reasons.

#include "hidswitch/app/DeviceRuntime.hpp"

#include "hidswitch/core/input/Keycode.hpp"
#include "hidswitch/core/protocol/PacketCodec.hpp"

namespace hidswitch::app {

using core::config::ConfigurationAccess;
using core::config::ConfigurationFieldRegistry;
using core::config::OutputSettings;
using core::config::ScreensaverMode;
using core::hid::PointerMovement;
using core::input::HotkeyCombination;
using core::input::HotkeyOptions;
using core::input::KeyboardModifier;
using core::input::KeyboardModifiers;
using core::input::KeyboardReport;
using core::input::Keycode;
using core::input::MouseMovementScaler;
using core::input::MouseReport;
using core::input::PointerMode;
using core::input::ScreenEdge;
using core::protocol::LinkMessageType;
using core::protocol::LinkPacket;
using hal::BoardRole;

namespace {

/// Left in the registers that survive a restart. Must match what the start-up
/// path looks for.
constexpr std::uint32_t kEnterConfigurationNote = 0xC0'4F'4E'46;

constexpr std::uint32_t kConsumerControlTag = 0x0100'0000;
constexpr std::uint32_t kSystemControlTag = 0x0200'0000;

constexpr int kAcknowledgementBlinks = 5;

/// Keycodes the operating systems use to lock a session.
constexpr Keycode kWindowsLockKey = Keycode::L;
constexpr Keycode kMacOsLockKey = Keycode::Q;

}  // namespace

// ---------------------------------------------------------------------------
//  Assembly of the two registries
// ---------------------------------------------------------------------------

void DeviceRuntime::registerHotkeys() {
    // Read as the list of key combinations the device claims for itself. Every
    // one of them is unavailable to the computer, so the set is kept small and
    // deliberately awkward to press by accident.
    const auto switchKey = static_cast<Keycode>(configuration_.current().switchHotkeyKeycode);

    hotkeys_.bind<&DeviceRuntime::toggleSelectedOutput>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::LeftControl)).withKey(switchKey),
        *this, "switch-computer");

    hotkeys_.bind<&DeviceRuntime::togglePrecisionMode>(
        HotkeyCombination(KeyboardModifier::RightAlt | KeyboardModifier::RightControl), *this,
        "precision-pointer", HotkeyOptions{true, true});

    hotkeys_.bind<&DeviceRuntime::toggleSwitchLock>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::RightControl)).withKey(Keycode::K),
        *this, "switch-lock", HotkeyOptions{false, true});

    hotkeys_.bind<&DeviceRuntime::lockBothComputers>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::RightControl)).withKey(Keycode::L),
        *this, "lock-both", HotkeyOptions{false, true});

    hotkeys_.bind<&DeviceRuntime::toggleGamingMode>(
        HotkeyCombination(KeyboardModifier::LeftControl | KeyboardModifier::RightShift)
            .withKey(Keycode::G),
        *this, "gaming-mode", HotkeyOptions{false, true});

    hotkeys_.bind<&DeviceRuntime::enableBouncingScreensaver>(
        HotkeyCombination(KeyboardModifier::LeftControl | KeyboardModifier::RightShift)
            .withKey(Keycode::S),
        *this, "screensaver-bouncing", HotkeyOptions{false, true});

    hotkeys_.bind<&DeviceRuntime::enableTwitchingScreensaver>(
        HotkeyCombination(KeyboardModifier::LeftControl | KeyboardModifier::RightShift)
            .withKey(Keycode::J),
        *this, "screensaver-twitching", HotkeyOptions{false, true});

    hotkeys_.bind<&DeviceRuntime::disableScreensaver>(
        HotkeyCombination(KeyboardModifier::LeftControl | KeyboardModifier::RightShift)
            .withKey(Keycode::X),
        *this, "screensaver-off", HotkeyOptions{false, true});

    hotkeys_.bind<&DeviceRuntime::enterConfigurationMode>(
        HotkeyCombination(KeyboardModifier::LeftControl | KeyboardModifier::RightShift)
            .withKey(Keycode::C)
            .withKey(Keycode::O),
        *this, "configuration-mode", HotkeyOptions{false, true});

    // Two keys held together for the destructive ones, so that neither happens
    // by a single mistaken press.
    hotkeys_.bind<&DeviceRuntime::wipeConfiguration>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::RightShift))
            .withKey(Keycode::F12)
            .withKey(Keycode::D),
        *this, "wipe-settings", HotkeyOptions{false, true});

    hotkeys_.bind<&DeviceRuntime::calibrateScreenBorder>(
        HotkeyCombination(KeyboardModifiers(KeyboardModifier::RightShift))
            .withKey(Keycode::F12)
            .withKey(Keycode::Y),
        *this, "calibrate-border", HotkeyOptions{false, true});

    hotkeys_.bind<&DeviceRuntime::enterBootloaderHere>(
        HotkeyCombination(KeyboardModifier::LeftShift | KeyboardModifier::RightShift)
            .withKey(Keycode::A),
        *this, "bootloader-this-board", HotkeyOptions{false, true});

    hotkeys_.bind<&DeviceRuntime::enterBootloaderOnPeer>(
        HotkeyCombination(KeyboardModifier::LeftShift | KeyboardModifier::RightShift)
            .withKey(Keycode::B),
        *this, "bootloader-other-board", HotkeyOptions{false, true});
}

void DeviceRuntime::registerLinkHandlers() {
    peerDispatcher_.bind<&DeviceRuntime::onPeerKeyboardReport>(LinkMessageType::KeyboardReport, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerPointerReport>(LinkMessageType::MouseReport, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerConsumerControl>(LinkMessageType::ConsumerControl,
                                                                *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerSystemControl>(LinkMessageType::SystemControl, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerSelectedOutput>(LinkMessageType::SelectOutput, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerKeyboardIndicators>(
        LinkMessageType::KeyboardLedState, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerSwitchLock>(LinkMessageType::SwitchLock, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerGamingMode>(LinkMessageType::GamingMode, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerPrecisionMode>(LinkMessageType::MouseZoom, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerScreensaverMode>(LinkMessageType::Screensaver, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerScreenBorders>(LinkMessageType::SyncScreenBorders,
                                                              *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerFlashLight>(LinkMessageType::FlashStatusLed, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerHeartbeat>(LinkMessageType::Heartbeat, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerFirmwareRequest>(
        LinkMessageType::RequestFirmwareBytes, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerFirmwareResponse>(
        LinkMessageType::FirmwareBytesResponse, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerEnterBootloader>(
        LinkMessageType::EnterFirmwareUpgrade, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerWipeConfiguration>(
        LinkMessageType::WipeConfiguration, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerSaveConfiguration>(
        LinkMessageType::SaveConfiguration, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerRestart>(LinkMessageType::Reboot, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerReadSetting>(LinkMessageType::GetConfigurationValue,
                                                            *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerWriteSetting>(LinkMessageType::SetConfigurationValue,
                                                             *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerReadAllSettings>(
        LinkMessageType::GetAllConfigurationValues, *this);
    peerDispatcher_.bind<&DeviceRuntime::onPeerProxiedMessage>(LinkMessageType::ProxyToPeer, *this);

    // The computer reaches a much smaller set, and through a policy that
    // refuses everything else before a handler is even looked up. The handlers
    // are the same objects; only what is allowed to reach them differs.
    computerDispatcher_.bind<&DeviceRuntime::onPeerReadSetting>(
        LinkMessageType::GetConfigurationValue, *this);
    computerDispatcher_.bind<&DeviceRuntime::onPeerWriteSetting>(
        LinkMessageType::SetConfigurationValue, *this);
    computerDispatcher_.bind<&DeviceRuntime::onPeerReadAllSettings>(
        LinkMessageType::GetAllConfigurationValues, *this);
    computerDispatcher_.bind<&DeviceRuntime::onPeerSaveConfiguration>(
        LinkMessageType::SaveConfiguration, *this);
    computerDispatcher_.bind<&DeviceRuntime::onPeerWipeConfiguration>(
        LinkMessageType::WipeConfiguration, *this);
    computerDispatcher_.bind<&DeviceRuntime::onPeerRestart>(LinkMessageType::Reboot, *this);
    computerDispatcher_.bind<&DeviceRuntime::onPeerFlashLight>(LinkMessageType::FlashStatusLed,
                                                               *this);
    computerDispatcher_.bind<&DeviceRuntime::onPeerProxiedMessage>(LinkMessageType::ProxyToPeer,
                                                                   *this);
}

// ---------------------------------------------------------------------------
//  From the computer
// ---------------------------------------------------------------------------

void DeviceRuntime::onComputerConnectionChanged(bool isConnected) {
    computerConnected_ = isConnected;

    if (!isConnected) {
        // Nothing can be delivered, and holding old reports would deliver them
        // all at once when the computer came back.
        keyboardQueue_.clear();
        pointerQueue_.clear();
        auxiliaryQueue_.clear();
    }
}

void DeviceRuntime::onKeyboardIndicatorsRequested(std::uint8_t indicatorBits) {
    requestedIndicators_[hal::toIndex(boardRole_)] = indicatorBits;

    refreshIndicators();

    // Passed on so the other board can show the same thing on whatever keyboard
    // is attached to it.
    sendToPeer(
        LinkPacket::ofByte(LinkMessageType::KeyboardLedState, static_cast<std::byte>(indicatorBits)));
}

void DeviceRuntime::onConfigurationFrameReceived(util::Span<const std::byte> frame) {
    const auto packet = core::protocol::PacketCodec::decode(frame);

    if (!packet.has_value()) {
        return;
    }

    // Through the restricted dispatcher, which refuses anything outside the
    // configuration set before a handler is looked up.
    static_cast<void>(computerDispatcher_.dispatch(*packet));
}

// ---------------------------------------------------------------------------
//  From the attached keyboard and mouse
// ---------------------------------------------------------------------------

void DeviceRuntime::onKeyboardReport(std::size_t slot, const KeyboardReport& report) {
    static_cast<void>(keyboards_.recordLocalKeyboard(slot, report));

    // Matched against the report from this keyboard alone rather than the
    // merged one, so that a hotkey is what someone actually pressed rather than
    // an accident of two keyboards being held at once.
    const auto* hotkey = hotkeys_.findMatch(report);

    if (hotkey != nullptr) {
        if (hotkey->options().acknowledgeWithLight) {
            blinkStatusLight(kAcknowledgementBlinks);
        }

        hotkey->invoke();

        if (!hotkey->options().passToComputer) {
            return;
        }
    }

    emitKeyboardReport(keyboards_.combined());
}

void DeviceRuntime::onPointerMovement(const PointerMovement& movement) {
    if (movement.isIdle(static_cast<std::uint8_t>(status_.heldMouseButtons))) {
        // A composite keyboard's pointer interface sends these constantly while
        // typing. Forwarding them would fight with wherever the user has put
        // the cursor.
        return;
    }

    const OutputSettings& settings = configuration_.current().outputs[selectedOutput_];

    MouseMovementScaler::Settings scaling;
    scaling.horizontalSpeed = settings.horizontalSpeed;
    scaling.verticalSpeed = settings.verticalSpeed;
    scaling.accelerationEnabled = configuration_.current().accelerationEnabled != 0;

    const auto scaled =
        MouseMovementScaler::scale(movement.deltaX, movement.deltaY, scaling, precisionMode_);

    const auto outcome = pointer_.moveBy(scaled.x, scaled.y,
                                         configuration_.current().edgeJumpThreshold);

    status_.pointerX = static_cast<std::int16_t>(outcome.position.x);
    status_.pointerY = static_cast<std::int16_t>(outcome.position.y);
    status_.heldMouseButtons = movement.buttons;

    MouseReport report;

    if (usingRelativePointer_ || gamingMode_) {
        // A game reading raw movement must be handed movement, not a position;
        // and a desktop the absolute pointer cannot address can only be held
        // with relative reports.
        report = MouseReport::ofMovement(static_cast<std::int16_t>(movement.deltaX),
                                         static_cast<std::int16_t>(movement.deltaY),
                                         movement.buttons);
    } else {
        report = MouseReport::atPosition(outcome.position, movement.buttons);
    }

    report.setWheel(static_cast<std::int8_t>(movement.wheel));
    report.setPan(static_cast<std::int8_t>(movement.pan));

    emitPointerReport(report);

    if (outcome.edgePressed != ScreenEdge::None) {
        applyScreenSwitch(outcome.edgePressed);
    }
}

void DeviceRuntime::onConsumerControl(std::uint16_t usage) {
    if (isDrivingSelectedComputer()) {
        static_cast<void>(auxiliaryQueue_.tryPush(kConsumerControlTag | usage));
        noteActivity();
        return;
    }

    LinkPacket packet(LinkMessageType::ConsumerControl);
    packet.writeAt<std::uint16_t>(0, usage);
    sendToPeer(packet);
}

void DeviceRuntime::onSystemControl(std::uint8_t usage) {
    if (isDrivingSelectedComputer()) {
        static_cast<void>(auxiliaryQueue_.tryPush(kSystemControlTag | usage));
        noteActivity();
        return;
    }

    sendToPeer(LinkPacket::ofByte(LinkMessageType::SystemControl, static_cast<std::byte>(usage)));
}

void DeviceRuntime::onDevicePresenceChanged(bool hasKeyboard, bool hasPointer) {
    keyboardAttached_ = hasKeyboard;
    pointerAttached_ = hasPointer;
    status_.keyboardConnected = hasKeyboard ? 1 : 0;

    // Visible confirmation that the port works, on both boards, which is the
    // quickest way to tell a dead cable from a dead device.
    blinkStatusLight(kAcknowledgementBlinks);
    sendToPeer(LinkPacket::ofFlag(LinkMessageType::FlashStatusLed, true));

    refreshIndicators();
}

// ---------------------------------------------------------------------------
//  From the other board
// ---------------------------------------------------------------------------

void DeviceRuntime::onPeerKeyboardReport(const LinkPacket& packet) {
    keyboards_.recordPeerKeyboards(KeyboardReport::fromWireBytes(packet.payload()));

    static_cast<void>(keyboardQueue_.tryPush(keyboards_.combined()));
    noteActivity();
}

void DeviceRuntime::onPeerPointerReport(const LinkPacket& packet) {
    const auto report = MouseReport::fromWireBytes(packet.payload());

    status_.pointerX = report.horizontal();
    status_.pointerY = report.vertical();
    status_.heldMouseButtons = report.buttons();

    if (report.mode() == PointerMode::Absolute) {
        // Kept in step so that a switch back to this board resumes from where
        // the pointer actually is.
        pointer_.setPosition({report.horizontal(), report.vertical()});
    }

    static_cast<void>(pointerQueue_.tryPush(report));
    noteActivity();
}

void DeviceRuntime::onPeerConsumerControl(const LinkPacket& packet) {
    static_cast<void>(auxiliaryQueue_.tryPush(kConsumerControlTag | packet.readAt<std::uint16_t>(0)));
    noteActivity();
}

void DeviceRuntime::onPeerSystemControl(const LinkPacket& packet) {
    static_cast<void>(
        auxiliaryQueue_.tryPush(kSystemControlTag | static_cast<std::uint8_t>(packet.byteAt(0))));
    noteActivity();
}

void DeviceRuntime::onPeerSelectedOutput(const LinkPacket& packet) {
    // Not echoed back, or the two boards would tell each other about the same
    // switch for ever.
    selectOutput(static_cast<std::uint8_t>(packet.byteAt(0)), false);
}

void DeviceRuntime::onPeerKeyboardIndicators(const LinkPacket& packet) {
    requestedIndicators_[hal::toIndex(hal::otherRole(boardRole_))] =
        static_cast<std::uint8_t>(packet.byteAt(0));

    refreshIndicators();
}

void DeviceRuntime::onPeerSwitchLock(const LinkPacket& packet) {
    switchLocked_ = packet.flagAt();
    status_.switchingLocked = switchLocked_ ? 1 : 0;
}

void DeviceRuntime::onPeerGamingMode(const LinkPacket& packet) {
    gamingMode_ = packet.flagAt();
}

void DeviceRuntime::onPeerPrecisionMode(const LinkPacket& packet) {
    precisionMode_ = packet.flagAt();
}

void DeviceRuntime::onPeerScreensaverMode(const LinkPacket& packet) {
    settingsForThisBoard().screensaver.mode = static_cast<std::uint8_t>(packet.byteAt(0));
    screensaver_.stop();
}

void DeviceRuntime::onPeerScreenBorders(const LinkPacket& packet) {
    OutputSettings& settings = settingsForSelectedOutput();

    settings.borderTop = packet.readAt<std::int32_t>(0);
    settings.borderBottom = packet.readAt<std::int32_t>(4);

    static_cast<void>(configuration_.save());
}

void DeviceRuntime::onPeerFlashLight(const LinkPacket& /*packet*/) {
    blinkStatusLight(kAcknowledgementBlinks);
}

void DeviceRuntime::onPeerHeartbeat(const LinkPacket& packet) {
    const auto peerVersion = packet.readAt<std::uint16_t>(0);

    // Only the board running the older build starts a transfer, so two boards
    // never trade images with each other.
    static_cast<void>(firmwareTransfer_.considerPeerVersion(peerVersion, status_.firmwareVersion));
}

void DeviceRuntime::onPeerFirmwareRequest(const LinkPacket& packet) {
    const auto response = firmwareTransfer_.answerRequest(packet);

    if (response.has_value()) {
        sendToPeer(*response);
    }
}

void DeviceRuntime::onPeerFirmwareResponse(const LinkPacket& packet) {
    firmwareTransfer_.acceptResponse(packet);
}

void DeviceRuntime::onPeerEnterBootloader(const LinkPacket& /*packet*/) {
    systemController_.restartIntoBootloader();
}

void DeviceRuntime::onPeerWipeConfiguration(const LinkPacket& /*packet*/) {
    static_cast<void>(configuration_.wipe());
}

void DeviceRuntime::onPeerSaveConfiguration(const LinkPacket& /*packet*/) {
    static_cast<void>(configuration_.save());
}

void DeviceRuntime::onPeerRestart(const LinkPacket& /*packet*/) {
    watchdogSupervisor_.requestReboot();
}

void DeviceRuntime::onPeerReadSetting(const LinkPacket& packet) {
    const auto index = static_cast<std::uint8_t>(packet.byteAt(0));
    const auto field = ConfigurationFieldRegistry::findByIndex(index);

    if (!field.has_value()) {
        return;
    }

    LinkPacket response(LinkMessageType::GetConfigurationValue);
    response.setByteAt(0, static_cast<std::byte>(index));

    ConfigurationAccess access{configuration_.mutableCurrent(), status_};
    static_cast<void>(field->read(access, response.mutablePayload().subspan(1)));

    // Answered on the interface the question is expected to come back on. The
    // configuration page reads its replies from the vendor interface; the peer
    // board reads them off the cable.
    if (configurationMode_) {
        const auto frame = core::protocol::PacketCodec::encode(response);
        static_cast<void>(computer_.sendVendorReport(util::Span<const std::byte>(frame)));
    } else {
        sendToPeer(response);
    }
}

void DeviceRuntime::onPeerWriteSetting(const LinkPacket& packet) {
    const auto index = static_cast<std::uint8_t>(packet.byteAt(0));
    const auto field = ConfigurationFieldRegistry::findByIndex(index);

    if (!field.has_value()) {
        return;
    }

    ConfigurationAccess access{configuration_.mutableCurrent(), status_};
    static_cast<void>(field->write(access, packet.payload().subspan(1)));

    // Changes stay in memory until asked to be saved, so that a page being
    // dragged through a slider does not write flash on every step.
    configurationModeDeadline_ = clock_.now() + util::seconds(300);
}

void DeviceRuntime::onPeerReadAllSettings(const LinkPacket& /*packet*/) {
    // The configuration page opens by asking for everything at once, rather
    // than knowing the indices in advance.
    for (std::size_t position = 0; position < ConfigurationFieldRegistry::size(); ++position) {
        const auto field = ConfigurationFieldRegistry::at(position);

        if (!field.has_value()) {
            continue;
        }

        LinkPacket request(LinkMessageType::GetConfigurationValue);
        request.setByteAt(0, static_cast<std::byte>(field->index()));

        onPeerReadSetting(request);
    }
}

void DeviceRuntime::onPeerProxiedMessage(const LinkPacket& packet) {
    // The wrapped message, unwrapped and sent onwards. The admission policy has
    // already judged both the wrapper and what it carries.
    LinkPacket forwarded = LinkPacket::ofBytes(static_cast<LinkMessageType>(packet.byteAt(0)),
                                               packet.payload().subspan(1));

    sendToPeer(forwarded);
}

// ---------------------------------------------------------------------------
//  Hotkey actions
// ---------------------------------------------------------------------------

void DeviceRuntime::toggleSelectedOutput() {
    if (switchLocked_) {
        return;
    }

    selectOutput(selectedOutput_ == 0 ? 1 : 0, true);
}

void DeviceRuntime::togglePrecisionMode() {
    precisionMode_ = !precisionMode_;
    sendToPeer(LinkPacket::ofFlag(LinkMessageType::MouseZoom, precisionMode_));
}

void DeviceRuntime::toggleSwitchLock() {
    switchLocked_ = !switchLocked_;
    status_.switchingLocked = switchLocked_ ? 1 : 0;
    sendToPeer(LinkPacket::ofFlag(LinkMessageType::SwitchLock, switchLocked_));
}

void DeviceRuntime::toggleGamingMode() {
    gamingMode_ = !gamingMode_;
    sendToPeer(LinkPacket::ofFlag(LinkMessageType::GamingMode, gamingMode_));
}

void DeviceRuntime::lockBothComputers() {
    // Sent to both, because leaving one unlocked defeats the point of the
    // shortcut: someone walking away wants everything locked, not half of it.
    for (std::size_t output = 0; output < core::config::DeviceConfiguration::kOutputCount; ++output) {
        const auto system = static_cast<core::switching::OperatingSystem>(
            configuration_.current().outputs[output].operatingSystem);

        KeyboardReport lockCombination;

        if (system == core::switching::OperatingSystem::MacOs) {
            lockCombination.setModifiers(KeyboardModifier::LeftControl | KeyboardModifier::LeftGui);
            lockCombination.addKeycode(core::input::toValue(kMacOsLockKey));
        } else {
            lockCombination.setModifiers(KeyboardModifiers(KeyboardModifier::LeftGui));
            lockCombination.addKeycode(core::input::toValue(kWindowsLockKey));
        }

        if (output == hal::toIndex(boardRole_)) {
            static_cast<void>(keyboardQueue_.tryPush(lockCombination));
            static_cast<void>(keyboardQueue_.tryPush(KeyboardReport{}));
        } else {
            sendToPeer(LinkPacket::ofObject(LinkMessageType::KeyboardReport, lockCombination));
            sendToPeer(LinkPacket::ofObject(LinkMessageType::KeyboardReport, KeyboardReport{}));
        }
    }
}

void DeviceRuntime::calibrateScreenBorder() {
    // The pointer's current height marks one edge of the usable band on this
    // screen. Which edge is decided by which half it is in, so one shortcut
    // sets both without needing two.
    OutputSettings& settings = settingsForSelectedOutput();
    const auto height = pointer_.position().y;

    if (height > core::input::kMaximumScreenCoordinate / 2) {
        settings.borderBottom = height;
    } else {
        settings.borderTop = height;
    }

    static_cast<void>(configuration_.save());

    LinkPacket packet(LinkMessageType::SyncScreenBorders);
    packet.writeAt<std::int32_t>(0, settings.borderTop);
    packet.writeAt<std::int32_t>(4, settings.borderBottom);
    sendToPeer(packet);
}

void DeviceRuntime::wipeConfiguration() {
    static_cast<void>(configuration_.wipe());
    sendToPeer(LinkPacket::ofFlag(LinkMessageType::WipeConfiguration, true));
}

void DeviceRuntime::enterConfigurationMode() {
    // The shape of the device changes, and a computer only reads that once, so
    // the change is made by leaving a note and restarting into it.
    if (!configurationMode_) {
        systemController_.leaveRestartNote(kEnterConfigurationNote);
    }

    releaseEverything();
    watchdogSupervisor_.requestReboot();
}

void DeviceRuntime::enterBootloaderHere() {
    systemController_.restartIntoBootloader();
}

void DeviceRuntime::enterBootloaderOnPeer() {
    sendToPeer(LinkPacket::ofFlag(LinkMessageType::EnterFirmwareUpgrade, true));
}

void DeviceRuntime::enableBouncingScreensaver() {
    settingsForSelectedOutput().screensaver.mode = static_cast<std::uint8_t>(ScreensaverMode::Bouncing);

    if (!isDrivingSelectedComputer()) {
        sendToPeer(LinkPacket::ofByte(LinkMessageType::Screensaver,
                                      static_cast<std::byte>(ScreensaverMode::Bouncing)));
    }
}

void DeviceRuntime::enableTwitchingScreensaver() {
    settingsForSelectedOutput().screensaver.mode =
        static_cast<std::uint8_t>(ScreensaverMode::Twitching);

    if (!isDrivingSelectedComputer()) {
        sendToPeer(LinkPacket::ofByte(LinkMessageType::Screensaver,
                                      static_cast<std::byte>(ScreensaverMode::Twitching)));
    }
}

void DeviceRuntime::disableScreensaver() {
    settingsForSelectedOutput().screensaver.mode = static_cast<std::uint8_t>(ScreensaverMode::Disabled);
    screensaver_.stop();

    if (!isDrivingSelectedComputer()) {
        sendToPeer(LinkPacket::ofByte(LinkMessageType::Screensaver,
                                      static_cast<std::byte>(ScreensaverMode::Disabled)));
    }
}

}  // namespace hidswitch::app
