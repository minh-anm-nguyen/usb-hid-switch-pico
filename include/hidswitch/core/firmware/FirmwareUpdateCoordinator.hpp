#pragma once

#include "hidswitch/core/protocol/Checksum.hpp"
#include "hidswitch/core/protocol/LinkPacket.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace hidswitch::core::firmware {

/// Where a firmware image is kept, and what can be done to it.
///
/// Narrow on purpose: a coordinator that could do more to flash than this would
/// be a coordinator that could brick the device in more ways.
class IFirmwareImageStore {
public:
    IFirmwareImageStore() = default;
    IFirmwareImageStore(const IFirmwareImageStore&) = delete;
    IFirmwareImageStore& operator=(const IFirmwareImageStore&) = delete;

    virtual ~IFirmwareImageStore() = default;

    /// Total bytes in an image, which both boards must agree on.
    [[nodiscard]] virtual std::uint32_t imageSize() const noexcept = 0;

    /// Reads four bytes of the running image, for answering a peer's request.
    [[nodiscard]] virtual std::uint32_t readWord(std::uint32_t address) const noexcept = 0;

    /// Writes one page of the image being received.
    [[nodiscard]] virtual bool writePage(std::uint32_t address,
                                         util::Span<const std::byte> page) noexcept = 0;

    /// The checksum of what is currently stored, computed the same way the
    /// sender computed it as it read the image out.
    [[nodiscard]] virtual std::uint32_t checksumOfStoredImage() const noexcept = 0;

    /// Destroys the start of the image so that the chip's own recovery
    /// bootloader takes over at the next reset.
    ///
    /// The last resort, and the only correct response to a transfer that
    /// completed with the wrong checksum: a half-written image that boots is far
    /// more dangerous than a device that visibly needs re-flashing by hand.
    [[nodiscard]] virtual bool invalidate() noexcept = 0;

protected:
    IFirmwareImageStore(IFirmwareImageStore&&) = default;
    IFirmwareImageStore& operator=(IFirmwareImageStore&&) = default;
};

/// Copies a firmware image from whichever board has the newer one.
///
/// Both boards are inside the same case, and updating them separately means
/// opening it twice and putting each into its bootloader by hand. Instead, each
/// board announces its version in its heartbeat, and the one running the older
/// build pulls the newer image across the serial link four bytes at a time.
///
/// Four bytes because that is what fits in a packet alongside the address, and
/// the address is echoed back with every response so a lost or reordered packet
/// is detected rather than silently corrupting the image. A transfer is a
/// strict sequence: one request outstanding at a time, and the next is only
/// sent once the previous has been answered correctly.
///
/// The whole image is checksummed as it arrives and the result compared against
/// what was actually written to flash. A mismatch destroys the image
/// deliberately, so the chip's recovery bootloader takes over at the next reset.
/// That is a worse outcome than a successful update and a much better one than
/// a device running an image that is subtly wrong.
class FirmwareUpdateCoordinator {
public:
    /// Bytes carried per response packet.
    static constexpr std::uint32_t kBytesPerPacket = 4;

    /// Bytes in a flash page, which is the unit a write must be aligned to.
    static constexpr std::uint32_t kPageSize = 256;

    /// Where a transfer has got to.
    enum class State : std::uint8_t {
        /// Nothing is happening, which is the normal state.
        Idle,

        /// A request has been sent and its answer is awaited.
        AwaitingResponse,

        /// The whole image arrived and its checksum matched. The device should
        /// now restart into it.
        Completed,

        /// The transfer went wrong. The image has been destroyed on purpose and
        /// the device needs recovering.
        Failed,
    };

    explicit FirmwareUpdateCoordinator(IFirmwareImageStore& store) noexcept;

    /// Considers starting a transfer, given the version the peer announced.
    ///
    /// Starts only when the peer is strictly newer, so two boards running the
    /// same build never trade images, and the older one is always the receiver.
    bool considerPeerVersion(std::uint16_t peerVersion, std::uint16_t ourVersion) noexcept;

    /// The next request to send, or nothing when there is nothing to ask for.
    ///
    /// Returns nothing while a request is outstanding, which is what keeps the
    /// transfer to one packet in flight and makes a lost packet stall the
    /// transfer rather than corrupt it.
    [[nodiscard]] std::optional<protocol::LinkPacket> nextRequest() noexcept;

    /// Takes in a response to the outstanding request.
    ///
    /// A response for any other address abandons the transfer: the sequence has
    /// been broken, and continuing would write the wrong bytes to the wrong
    /// place.
    void acceptResponse(const protocol::LinkPacket& packet) noexcept;

    /// Builds the reply to a peer's request for part of our own image.
    ///
    /// Answering does not change any state here — a board can serve its image
    /// to the other one while doing nothing else about updates.
    [[nodiscard]] std::optional<protocol::LinkPacket> answerRequest(
        const protocol::LinkPacket& packet) const noexcept;

    [[nodiscard]] State state() const noexcept { return state_; }

    [[nodiscard]] bool isTransferring() const noexcept { return state_ == State::AwaitingResponse; }

    /// How far through the image the transfer has got.
    [[nodiscard]] std::uint32_t bytesReceived() const noexcept { return nextAddress_; }

    /// The version being fetched, once a transfer has started.
    [[nodiscard]] std::uint16_t incomingVersion() const noexcept { return incomingVersion_; }

    /// Abandons a transfer in progress without destroying anything.
    void abandon() noexcept;

    [[nodiscard]] static std::string_view describe(State state) noexcept;

private:
    /// Writes the page just completed, if the address reached a page boundary.
    [[nodiscard]] bool flushPageIfComplete() noexcept;

    /// Checks what arrived against what was written and settles the outcome.
    void finish() noexcept;

    IFirmwareImageStore& store_;

    State state_ = State::Idle;

    /// The address the next request will ask for, which is also how many bytes
    /// have been accepted so far.
    std::uint32_t nextAddress_ = 0;

    /// True while a request is outstanding.
    bool requestOutstanding_ = false;

    std::uint16_t incomingVersion_ = 0;

    protocol::Crc32 receivedChecksum_;

    /// Assembled here and written a page at a time, because flash cannot be
    /// programmed four bytes at a time.
    std::array<std::byte, kPageSize> pageBuffer_{};
};

}  // namespace hidswitch::core::firmware
