// Covers routing an arriving packet to its handler, and the admission policy
// that decides whether it should be interpreted at all.
//
// The admission tests are the security-relevant ones. The premise of a hardware
// switch is that the computer on one side cannot reach the computer on the
// other; the vendor interface is the only path from a host into the firmware,
// and these tests pin down exactly how far along it a host can get.

#include <doctest.h>

#include "hidswitch/core/protocol/LinkMessageDispatcher.hpp"
#include "hidswitch/core/protocol/LinkPacket.hpp"
#include "hidswitch/core/protocol/MessageAdmissionPolicy.hpp"

#include <cstddef>
#include <cstdint>

namespace {

using namespace hidswitch::core::protocol;

/// Stands in for the objects the composition root wires up: something that owns
/// state and exposes methods to be bound to message types.
class RecordingReceiver {
public:
    void onSelectOutput(const LinkPacket& packet) {
        ++selectOutputCalls;
        lastSelectedOutput = static_cast<std::uint8_t>(packet.byteAt(0));
    }

    void onReboot(const LinkPacket&) { ++rebootCalls; }

    int selectOutputCalls = 0;
    int rebootCalls = 0;
    std::uint8_t lastSelectedOutput = 0xFF;
};

/// A packet wrapping another message for the peer board, as a host attached to
/// one board sends when addressing the other.
LinkPacket proxyCarrying(LinkMessageType wrapped) {
    LinkPacket packet(LinkMessageType::ProxyToPeer);
    packet.setByteAt(0, static_cast<std::byte>(wrapped));
    return packet;
}

}  // namespace

TEST_SUITE("protocol.dispatcher") {

TEST_CASE("a bound method runs for its message type") {
    RecordingReceiver receiver;
    LinkMessageDispatcher dispatcher;

    REQUIRE(dispatcher.bind<&RecordingReceiver::onSelectOutput>(LinkMessageType::SelectOutput,
                                                                receiver));

    const auto outcome =
        dispatcher.dispatch(LinkPacket::ofByte(LinkMessageType::SelectOutput, std::byte{1}));

    CHECK(outcome == LinkMessageDispatcher::Outcome::Handled);
    CHECK(receiver.selectOutputCalls == 1);
    CHECK(receiver.lastSelectedOutput == 1);
}

TEST_CASE("each message type reaches only its own handler") {
    RecordingReceiver receiver;
    LinkMessageDispatcher dispatcher;

    dispatcher.bind<&RecordingReceiver::onSelectOutput>(LinkMessageType::SelectOutput, receiver);
    dispatcher.bind<&RecordingReceiver::onReboot>(LinkMessageType::Reboot, receiver);

    dispatcher.dispatch(LinkPacket(LinkMessageType::Reboot));
    dispatcher.dispatch(LinkPacket(LinkMessageType::Reboot));

    CHECK(receiver.rebootCalls == 2);
    CHECK(receiver.selectOutputCalls == 0);
}

TEST_CASE("an unregistered type is reported rather than treated as an error") {
    // Expected whenever the peer runs a newer build with messages this one does
    // not have. The link must stay usable for everything both sides understand.
    LinkMessageDispatcher dispatcher;

    const auto outcome = dispatcher.dispatch(LinkPacket(LinkMessageType::GamingMode));

    CHECK(outcome == LinkMessageDispatcher::Outcome::NoHandler);
    CHECK(dispatcher.unhandledCount() == 1);
    CHECK_FALSE(dispatcher.hasHandlerFor(LinkMessageType::GamingMode));
}

TEST_CASE("a type value outside the protocol range is rejected") {
    LinkMessageDispatcher dispatcher;
    LinkPacket packet;
    packet.setType(static_cast<LinkMessageType>(200));

    CHECK(dispatcher.dispatch(packet) == LinkMessageDispatcher::Outcome::TypeOutOfRange);
    CHECK_FALSE(dispatcher.registerHandler(static_cast<LinkMessageType>(200), nullptr, nullptr));
}

TEST_CASE("re-registering a type replaces the previous handler") {
    RecordingReceiver first;
    RecordingReceiver second;
    LinkMessageDispatcher dispatcher;

    dispatcher.bind<&RecordingReceiver::onReboot>(LinkMessageType::Reboot, first);
    dispatcher.bind<&RecordingReceiver::onReboot>(LinkMessageType::Reboot, second);

    dispatcher.dispatch(LinkPacket(LinkMessageType::Reboot));

    CHECK(first.rebootCalls == 0);
    CHECK(second.rebootCalls == 1);
}

TEST_CASE("the peer board may send any known message") {
    constexpr auto policy = MessageAdmissionPolicy::forPeerBoard();

    CHECK(policy.admits(LinkMessageType::KeyboardReport));
    CHECK(policy.admits(LinkMessageType::MouseReport));
    CHECK(policy.admits(LinkMessageType::FirmwareBytesResponse));
    CHECK(policy.admits(LinkMessageType::SetConfigurationValue));
}

TEST_CASE("no policy admits the reserved zero type") {
    // Reserved so that a run of zero bytes can never be actionable, whatever
    // the source.
    CHECK_FALSE(MessageAdmissionPolicy::forPeerBoard().admits(LinkMessageType::None));
    CHECK_FALSE(MessageAdmissionPolicy::forConfigurationEndpoint().admits(LinkMessageType::None));
}

TEST_CASE("the attached computer may only configure the device") {
    constexpr auto policy = MessageAdmissionPolicy::forConfigurationEndpoint();

    SUBCASE("configuration messages are admitted") {
        CHECK(policy.admits(LinkMessageType::GetConfigurationValue));
        CHECK(policy.admits(LinkMessageType::SetConfigurationValue));
        CHECK(policy.admits(LinkMessageType::GetAllConfigurationValues));
        CHECK(policy.admits(LinkMessageType::SaveConfiguration));
        CHECK(policy.admits(LinkMessageType::WipeConfiguration));
        CHECK(policy.admits(LinkMessageType::Reboot));
        CHECK(policy.admits(LinkMessageType::FlashStatusLed));
    }

    SUBCASE("input messages are refused") {
        // The entire point of the device: a host cannot inject keystrokes or
        // pointer movement into the computer on the other side.
        CHECK_FALSE(policy.admits(LinkMessageType::KeyboardReport));
        CHECK_FALSE(policy.admits(LinkMessageType::MouseReport));
        CHECK_FALSE(policy.admits(LinkMessageType::ConsumerControl));
        CHECK_FALSE(policy.admits(LinkMessageType::SystemControl));
    }

    SUBCASE("messages that would move control around are refused") {
        CHECK_FALSE(policy.admits(LinkMessageType::SelectOutput));
        CHECK_FALSE(policy.admits(LinkMessageType::SwitchLock));
        CHECK_FALSE(policy.admits(LinkMessageType::EnterFirmwareUpgrade));
        CHECK_FALSE(policy.admits(LinkMessageType::RequestFirmwareBytes));
    }
}

TEST_CASE("a proxy is judged by the message it carries as well as by itself") {
    constexpr auto policy = MessageAdmissionPolicy::forConfigurationEndpoint();

    SUBCASE("carrying something permitted") {
        CHECK(policy.admitsPacket(proxyCarrying(LinkMessageType::SaveConfiguration)));
    }

    SUBCASE("carrying something forbidden") {
        // Without the inner check, admitting the proxy would admit the whole
        // protocol through it.
        CHECK_FALSE(policy.admitsPacket(proxyCarrying(LinkMessageType::KeyboardReport)));
        CHECK_FALSE(policy.admitsPacket(proxyCarrying(LinkMessageType::SelectOutput)));
    }

    SUBCASE("carrying another proxy") {
        // Refused outright rather than unwrapped again, so the depth of the
        // check never becomes a function of attacker-supplied data.
        CHECK_FALSE(policy.admitsPacket(proxyCarrying(LinkMessageType::ProxyToPeer)));
    }
}

TEST_CASE("an impermissible packet never reaches its handler") {
    RecordingReceiver receiver;
    LinkMessageDispatcher dispatcher{MessageAdmissionPolicy::forConfigurationEndpoint()};

    dispatcher.bind<&RecordingReceiver::onSelectOutput>(LinkMessageType::SelectOutput, receiver);

    const auto outcome =
        dispatcher.dispatch(LinkPacket::ofByte(LinkMessageType::SelectOutput, std::byte{1}));

    CHECK(outcome == LinkMessageDispatcher::Outcome::NotAdmitted);
    CHECK(receiver.selectOutputCalls == 0);
    CHECK(dispatcher.notAdmittedCount() == 1);
}

TEST_CASE("a dispatcher admits its peer by default") {
    RecordingReceiver receiver;
    LinkMessageDispatcher dispatcher;

    dispatcher.bind<&RecordingReceiver::onSelectOutput>(LinkMessageType::SelectOutput, receiver);
    dispatcher.dispatch(LinkPacket::ofByte(LinkMessageType::SelectOutput, std::byte{0}));

    CHECK(receiver.selectOutputCalls == 1);
    CHECK(dispatcher.notAdmittedCount() == 0);
}

TEST_CASE("a policy admits nothing until told otherwise") {
    constexpr MessageAdmissionPolicy empty;

    CHECK(empty.admittedMask() == 0);
    CHECK_FALSE(empty.admits(LinkMessageType::Heartbeat));
}

TEST_CASE("policies are built during compilation") {
    // The masks are constants in flash, not something assembled at start-up.
    static_assert(MessageAdmissionPolicy::forConfigurationEndpoint().admits(
                      LinkMessageType::SaveConfiguration),
                  "the configuration policy must be a constant expression");
    static_assert(!MessageAdmissionPolicy::forConfigurationEndpoint().admits(
                      LinkMessageType::KeyboardReport),
                  "input must be excluded at compile time");

    CHECK(true);
}

}  // TEST_SUITE("protocol.dispatcher")
