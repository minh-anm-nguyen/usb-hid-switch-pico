// Covers copying a firmware image from one board to the other.
//
// This is the one thing in the firmware that can leave the device unusable, so
// the tests are mostly about what happens when the transfer goes wrong: a lost
// packet, a reordered one, a flash write that does not take. In every case the
// image must either be correct or be visibly destroyed — never subtly wrong.

#include <doctest.h>

#include "fakes/FakeFirmwareImageStore.hpp"

#include "hidswitch/core/firmware/FirmwareUpdateCoordinator.hpp"
#include "hidswitch/core/protocol/LinkPacket.hpp"

#include <cstdint>

namespace {

using namespace hidswitch::core::firmware;
using hidswitch::core::protocol::LinkMessageType;
using hidswitch::core::protocol::LinkPacket;
using hidswitch::testing::FakeFirmwareImageStore;

using State = FirmwareUpdateCoordinator::State;

/// Two pages, which is enough to exercise page-boundary writes without making
/// the tests slow.
constexpr std::uint32_t kTestImageSize = 2 * FirmwareUpdateCoordinator::kPageSize;

/// A pair of boards: the sender holds the newer image, the receiver pulls it.
struct TransferFixture {
    FakeFirmwareImageStore senderStore{kTestImageSize};
    FakeFirmwareImageStore receiverStore{kTestImageSize};

    FirmwareUpdateCoordinator sender{senderStore};
    FirmwareUpdateCoordinator receiver{receiverStore};

    TransferFixture() { senderStore.fillWithPattern(); }

    /// Runs the exchange to completion, or until nothing more is requested.
    void runToCompletion(std::size_t packetLimit = 10'000) {
        for (std::size_t sent = 0; sent < packetLimit; ++sent) {
            const auto request = receiver.nextRequest();

            if (!request.has_value()) {
                return;
            }

            const auto response = sender.answerRequest(*request);

            if (!response.has_value()) {
                return;
            }

            receiver.acceptResponse(*response);
        }
    }
};

}  // namespace

TEST_SUITE("firmware.updater") {

TEST_CASE("a newer peer starts a transfer") {
    TransferFixture fixture;

    CHECK(fixture.receiver.considerPeerVersion(200, 100));
    CHECK(fixture.receiver.state() == State::AwaitingResponse);
    CHECK(fixture.receiver.incomingVersion() == 200);
}

TEST_CASE("an equal or older peer starts nothing") {
    // Two boards running the same build must never start trading images, and
    // the older one is always the receiver.
    TransferFixture fixture;

    CHECK_FALSE(fixture.receiver.considerPeerVersion(100, 100));
    CHECK_FALSE(fixture.receiver.considerPeerVersion(50, 100));
    CHECK(fixture.receiver.state() == State::Idle);
}

TEST_CASE("a transfer already running is not restarted") {
    TransferFixture fixture;

    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));
    CHECK_FALSE(fixture.receiver.considerPeerVersion(300, 100));
    CHECK(fixture.receiver.incomingVersion() == 200);
}

TEST_CASE("a whole image is copied across and verified") {
    TransferFixture fixture;

    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));
    fixture.runToCompletion();

    CHECK(fixture.receiver.state() == State::Completed);
    CHECK(fixture.receiver.bytesReceived() == kTestImageSize);
    CHECK(fixture.receiverStore.image == fixture.senderStore.image);
    CHECK(fixture.receiverStore.invalidateCount == 0);
}

TEST_CASE("the image is written a page at a time") {
    // Flash cannot be programmed four bytes at a time, so the packets are
    // assembled into pages first.
    TransferFixture fixture;

    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));
    fixture.runToCompletion();

    CHECK(fixture.receiverStore.writtenPages == 2);
}

TEST_CASE("only one request is outstanding at a time") {
    // Which is what makes a lost packet stall the transfer rather than corrupt
    // it: nothing further is asked for until the last answer arrives.
    TransferFixture fixture;
    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));

    const auto first = fixture.receiver.nextRequest();
    REQUIRE(first.has_value());

    CHECK_FALSE(fixture.receiver.nextRequest().has_value());

    const auto response = fixture.sender.answerRequest(*first);
    REQUIRE(response.has_value());
    fixture.receiver.acceptResponse(*response);

    CHECK(fixture.receiver.nextRequest().has_value());
}

TEST_CASE("requests walk the image four bytes at a time") {
    TransferFixture fixture;
    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));

    const auto first = fixture.receiver.nextRequest();
    REQUIRE(first.has_value());
    CHECK(first->type() == LinkMessageType::RequestFirmwareBytes);
    CHECK(first->readAt<std::uint32_t>(0) == 0);

    fixture.receiver.acceptResponse(*fixture.sender.answerRequest(*first));

    const auto second = fixture.receiver.nextRequest();
    REQUIRE(second.has_value());
    CHECK(second->readAt<std::uint32_t>(0) == FirmwareUpdateCoordinator::kBytesPerPacket);
}

TEST_CASE("a response carries the bytes at the address it echoes") {
    TransferFixture fixture;

    LinkPacket request(LinkMessageType::RequestFirmwareBytes);
    request.writeAt<std::uint32_t>(0, 8);

    const auto response = fixture.sender.answerRequest(request);

    REQUIRE(response.has_value());
    CHECK(response->type() == LinkMessageType::FirmwareBytesResponse);
    CHECK(response->readAt<std::uint32_t>(0) == 8);
    CHECK(response->readAt<std::uint32_t>(4) == fixture.senderStore.readWord(8));
}

TEST_CASE("a request past the end of the image is not answered") {
    TransferFixture fixture;

    LinkPacket request(LinkMessageType::RequestFirmwareBytes);
    request.writeAt<std::uint32_t>(0, kTestImageSize + 4);

    CHECK_FALSE(fixture.sender.answerRequest(request).has_value());
}

TEST_CASE("a response for the wrong address abandons the transfer") {
    // The sequence has been broken — a packet was lost, duplicated or
    // reordered. Continuing would write the wrong bytes to the wrong place.
    TransferFixture fixture;
    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));

    const auto request = fixture.receiver.nextRequest();
    REQUIRE(request.has_value());

    LinkPacket wrongAddress(LinkMessageType::FirmwareBytesResponse);
    wrongAddress.writeAt<std::uint32_t>(0, 999);
    wrongAddress.writeAt<std::uint32_t>(4, 0xDEADBEEF);

    fixture.receiver.acceptResponse(wrongAddress);

    CHECK(fixture.receiver.state() == State::Idle);
    CHECK(fixture.receiver.bytesReceived() == 0);
    CHECK(fixture.receiverStore.invalidateCount == 0);
}

TEST_CASE("a transfer abandoned that way can be started again") {
    TransferFixture fixture;
    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));

    LinkPacket wrongAddress(LinkMessageType::FirmwareBytesResponse);
    wrongAddress.writeAt<std::uint32_t>(0, 999);

    REQUIRE(fixture.receiver.nextRequest().has_value());
    fixture.receiver.acceptResponse(wrongAddress);

    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));
    fixture.runToCompletion();

    CHECK(fixture.receiver.state() == State::Completed);
}

TEST_CASE("a flash write that does not take is caught by the checksum") {
    // A worn-out flash cell that refuses to change looks like a successful
    // write. Comparing what arrived against what actually reached flash catches
    // it, which comparing the transfer against itself would not.
    TransferFixture fixture;
    fixture.receiverStore.corruptEveryWrite = true;

    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));
    fixture.runToCompletion();

    CHECK(fixture.receiver.state() == State::Failed);
    CHECK(fixture.receiverStore.invalidateCount == 1);
}

TEST_CASE("a page write that fails outright destroys the image") {
    // A half-written image that boots is far more dangerous than a device that
    // visibly needs re-flashing by hand.
    TransferFixture fixture;
    fixture.receiverStore.failWriteAtPage = 1;

    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));
    fixture.runToCompletion();

    CHECK(fixture.receiver.state() == State::Failed);
    CHECK(fixture.receiverStore.invalidateCount == 1);
}

TEST_CASE("nothing is requested while idle") {
    TransferFixture fixture;

    CHECK_FALSE(fixture.receiver.nextRequest().has_value());
}

TEST_CASE("a response arriving while idle is ignored") {
    TransferFixture fixture;

    LinkPacket stray(LinkMessageType::FirmwareBytesResponse);
    stray.writeAt<std::uint32_t>(0, 0);

    fixture.receiver.acceptResponse(stray);

    CHECK(fixture.receiver.state() == State::Idle);
    CHECK(fixture.receiverStore.writtenPages == 0);
}

TEST_CASE("a packet of the wrong type is ignored") {
    TransferFixture fixture;
    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));
    REQUIRE(fixture.receiver.nextRequest().has_value());

    fixture.receiver.acceptResponse(LinkPacket(LinkMessageType::Heartbeat));

    CHECK(fixture.receiver.state() == State::AwaitingResponse);
    CHECK(fixture.receiver.bytesReceived() == 0);

    CHECK_FALSE(fixture.sender.answerRequest(LinkPacket(LinkMessageType::Heartbeat)).has_value());
}

TEST_CASE("a transfer can be abandoned deliberately without harm") {
    TransferFixture fixture;
    REQUIRE(fixture.receiver.considerPeerVersion(200, 100));

    fixture.receiver.abandon();

    CHECK(fixture.receiver.state() == State::Idle);
    CHECK(fixture.receiverStore.invalidateCount == 0);
    CHECK_FALSE(fixture.receiver.nextRequest().has_value());
}

TEST_CASE("states have readable names") {
    CHECK(FirmwareUpdateCoordinator::describe(State::Idle) == "idle");
    CHECK(FirmwareUpdateCoordinator::describe(State::Completed) == "completed");
    CHECK(FirmwareUpdateCoordinator::describe(State::Failed) == "failed");
}

}  // TEST_SUITE("firmware.updater")
