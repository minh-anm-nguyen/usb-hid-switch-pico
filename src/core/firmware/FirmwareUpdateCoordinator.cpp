#include "hidswitch/core/firmware/FirmwareUpdateCoordinator.hpp"

namespace hidswitch::core::firmware {

using protocol::LinkMessageType;
using protocol::LinkPacket;

namespace {

/// Payload layout of a request and its response.
///
///     bytes 0-3  address being asked for
///     bytes 4-7  the four bytes at that address, in a response
constexpr std::size_t kAddressOffset = 0;
constexpr std::size_t kDataOffset = 4;

}  // namespace

FirmwareUpdateCoordinator::FirmwareUpdateCoordinator(IFirmwareImageStore& store) noexcept
    : store_(store) {}

bool FirmwareUpdateCoordinator::considerPeerVersion(std::uint16_t peerVersion,
                                                    std::uint16_t ourVersion) noexcept {
    if (state_ == State::AwaitingResponse) {
        return false;
    }

    // Strictly newer. Two boards running the same build must never start
    // trading images with each other, and the older one is always the receiver.
    if (peerVersion <= ourVersion) {
        return false;
    }

    state_ = State::AwaitingResponse;
    nextAddress_ = 0;
    requestOutstanding_ = false;
    incomingVersion_ = peerVersion;
    receivedChecksum_.reset();
    pageBuffer_ = {};

    return true;
}

std::optional<LinkPacket> FirmwareUpdateCoordinator::nextRequest() noexcept {
    if (state_ != State::AwaitingResponse || requestOutstanding_) {
        return std::nullopt;
    }

    if (nextAddress_ >= store_.imageSize()) {
        finish();
        return std::nullopt;
    }

    LinkPacket request(LinkMessageType::RequestFirmwareBytes);
    request.writeAt<std::uint32_t>(kAddressOffset, nextAddress_);

    requestOutstanding_ = true;

    return request;
}

std::optional<LinkPacket> FirmwareUpdateCoordinator::answerRequest(
    const LinkPacket& packet) const noexcept {
    if (packet.type() != LinkMessageType::RequestFirmwareBytes) {
        return std::nullopt;
    }

    const auto address = packet.readAt<std::uint32_t>(kAddressOffset);

    if (address >= store_.imageSize()) {
        return std::nullopt;
    }

    LinkPacket response(LinkMessageType::FirmwareBytesResponse);
    response.writeAt<std::uint32_t>(kAddressOffset, address);
    response.writeAt<std::uint32_t>(kDataOffset, store_.readWord(address));

    return response;
}

void FirmwareUpdateCoordinator::acceptResponse(const LinkPacket& packet) noexcept {
    if (state_ != State::AwaitingResponse || !requestOutstanding_) {
        return;
    }

    if (packet.type() != LinkMessageType::FirmwareBytesResponse) {
        return;
    }

    const auto address = packet.readAt<std::uint32_t>(kAddressOffset);

    if (address != nextAddress_) {
        // The sequence has been broken — a packet was lost, duplicated or
        // reordered. Continuing would write the wrong bytes to the wrong place,
        // so the transfer is abandoned and can be started again from scratch.
        abandon();
        return;
    }

    const std::uint32_t offsetWithinPage = address % kPageSize;

    for (std::uint32_t index = 0; index < kBytesPerPacket; ++index) {
        const auto value = packet.byteAt(kDataOffset + index);

        pageBuffer_[offsetWithinPage + index] = value;
        receivedChecksum_.update(value);
    }

    nextAddress_ += kBytesPerPacket;
    requestOutstanding_ = false;

    if (!flushPageIfComplete()) {
        state_ = State::Failed;
        static_cast<void>(store_.invalidate());
        return;
    }

    if (nextAddress_ >= store_.imageSize()) {
        finish();
    }
}

bool FirmwareUpdateCoordinator::flushPageIfComplete() noexcept {
    if (nextAddress_ % kPageSize != 0) {
        return true;
    }

    const std::uint32_t pageStart = nextAddress_ - kPageSize;

    return store_.writePage(pageStart, util::Span<const std::byte>(pageBuffer_));
}

void FirmwareUpdateCoordinator::finish() noexcept {
    requestOutstanding_ = false;

    // What arrived, against what actually reached flash. Comparing the two
    // catches a failing write as well as a corrupted transfer.
    if (receivedChecksum_.digest() == store_.checksumOfStoredImage()) {
        state_ = State::Completed;
        return;
    }

    // A half-written image that boots is far more dangerous than a device that
    // visibly needs re-flashing by hand.
    state_ = State::Failed;
    static_cast<void>(store_.invalidate());
}

void FirmwareUpdateCoordinator::abandon() noexcept {
    state_ = State::Idle;
    nextAddress_ = 0;
    requestOutstanding_ = false;
    incomingVersion_ = 0;
    receivedChecksum_.reset();
}

std::string_view FirmwareUpdateCoordinator::describe(State state) noexcept {
    switch (state) {
        case State::Idle:
            return "idle";
        case State::AwaitingResponse:
            return "awaiting-response";
        case State::Completed:
            return "completed";
        case State::Failed:
            return "failed";
    }

    return "unrecognised";
}

}  // namespace hidswitch::core::firmware
