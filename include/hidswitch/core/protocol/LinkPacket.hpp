#pragma once

#include "hidswitch/core/protocol/LinkMessageType.hpp"
#include "hidswitch/util/ByteAccess.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace hidswitch::core::protocol {

/// One message on the board-to-board link: a type and a fixed eight-byte
/// payload.
///
/// Every message is the same length regardless of how much it actually carries.
/// That wastes a few bytes on the messages that only need one, and buys two
/// things worth far more on a link with no flow control: the receiver can
/// resynchronise after corruption by scanning for a preamble at a known stride,
/// and the transmit queue is an array of fixed-size slots rather than anything
/// that has to manage variable-length storage.
///
/// The payload is deliberately untyped here. What the eight bytes mean depends
/// on the message type, and that interpretation belongs to the handler for that
/// type rather than to the transport.
class LinkPacket {
public:
    /// Bytes of payload in every packet, whatever the message type.
    static constexpr std::size_t kPayloadSize = 8;

    using Payload = std::array<std::byte, kPayloadSize>;

    constexpr LinkPacket() noexcept = default;

    /// A packet of the given type with an all-zero payload, which is what the
    /// messages that are pure signals need.
    constexpr explicit LinkPacket(LinkMessageType type) noexcept : type_(type) {}

    /// A packet carrying a single byte, the shape of every on/off message —
    /// switch lock, gaming mode, LED state.
    [[nodiscard]] static constexpr LinkPacket ofByte(LinkMessageType type, std::byte value) noexcept {
        LinkPacket packet(type);
        packet.payload_[0] = value;
        return packet;
    }

    /// A packet carrying a boolean, spelled out because so many messages are
    /// exactly that and `ofByte(type, std::byte{1})` reads as a magic number.
    [[nodiscard]] static constexpr LinkPacket ofFlag(LinkMessageType type, bool enabled) noexcept {
        return ofByte(type, static_cast<std::byte>(enabled ? 1 : 0));
    }

    /// A packet carrying the leading bytes of `source`. Anything past the
    /// payload size is dropped rather than overflowing, and a shorter source
    /// leaves the remaining bytes zero.
    [[nodiscard]] static LinkPacket ofBytes(LinkMessageType type,
                                            util::Span<const std::byte> source) noexcept;

    /// A packet carrying an object small enough to fit, such as a HID report or
    /// a pair of screen border coordinates. The object's layout is the payload
    /// layout, so only fixed-layout types belong here.
    template <typename Trivial>
    [[nodiscard]] static LinkPacket ofObject(LinkMessageType type, const Trivial& object) noexcept {
        static_assert(std::is_trivially_copyable_v<Trivial>, "only trivially copyable objects");
        static_assert(sizeof(Trivial) <= kPayloadSize, "the object must fit in one packet");

        LinkPacket packet(type);
        std::memcpy(packet.payload_.data(), &object, sizeof(Trivial));
        return packet;
    }

    [[nodiscard]] constexpr LinkMessageType type() const noexcept { return type_; }

    constexpr void setType(LinkMessageType type) noexcept { type_ = type; }

    [[nodiscard]] constexpr util::Span<const std::byte> payload() const noexcept {
        return util::Span<const std::byte>(payload_.data(), kPayloadSize);
    }

    [[nodiscard]] constexpr util::Span<std::byte> mutablePayload() noexcept {
        return util::Span<std::byte>(payload_.data(), kPayloadSize);
    }

    /// Payload byte at `offset`. Reading past the end yields zero rather than
    /// running off, because the offsets come from message handlers keyed on a
    /// type byte that arrived over a wire.
    [[nodiscard]] constexpr std::byte byteAt(std::size_t offset) const noexcept {
        return offset < kPayloadSize ? payload_[offset] : std::byte{0};
    }

    constexpr void setByteAt(std::size_t offset, std::byte value) noexcept {
        if (offset < kPayloadSize) {
            payload_[offset] = value;
        }
    }

    /// The payload byte at `offset` read as a boolean, the form every on/off
    /// message takes.
    [[nodiscard]] constexpr bool flagAt(std::size_t offset = 0) const noexcept {
        return byteAt(offset) != std::byte{0};
    }

    /// A little-endian integer starting at byte `offset` of the payload.
    /// Out-of-range reads yield zero, as with byteAt().
    template <typename Integer>
    [[nodiscard]] Integer readAt(std::size_t offset) const noexcept {
        return util::readLittleEndian<Integer>(payload(), offset);
    }

    /// Writes a little-endian integer at byte `offset` of the payload. A value
    /// that would not fit is dropped rather than truncated.
    template <typename Integer>
    void writeAt(std::size_t offset, Integer value) noexcept {
        util::writeLittleEndian<Integer>(mutablePayload(), offset, value);
    }

    /// Rebuilds an object from the payload. Returns false, leaving `object`
    /// untouched, when the type is larger than the payload.
    template <typename Trivial>
    [[nodiscard]] bool readObject(Trivial& object) const noexcept {
        static_assert(std::is_trivially_copyable_v<Trivial>, "only trivially copyable objects");
        return util::readObject(payload(), 0, object);
    }

    friend constexpr bool operator==(const LinkPacket& left, const LinkPacket& right) noexcept {
        return left.type_ == right.type_ && left.payload_ == right.payload_;
    }

    friend constexpr bool operator!=(const LinkPacket& left, const LinkPacket& right) noexcept {
        return !(left == right);
    }

private:
    LinkMessageType type_ = LinkMessageType::None;
    Payload payload_{};
};

// The packet is copied into and out of the transmit queue by value, so it has
// to stay something a queue can hold without any lifetime management at all.
static_assert(std::is_trivially_copyable_v<LinkPacket>,
              "LinkPacket is queued by value and must remain trivially copyable");

}  // namespace hidswitch::core::protocol
