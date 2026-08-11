// Covers recovering packet boundaries from an unframed byte stream.
//
// The framer is the part of the link most exposed to the physical world: a
// board reset mid-transmission, a cable reconnected, a receiver that started
// listening halfway through a packet. Each of those leaves the stream in a
// state the framer has to work out of unaided, so the tests here are mostly
// about what happens when the input is not a clean sequence of packets.

#include <doctest.h>

#include "hidswitch/core/protocol/PacketCodec.hpp"
#include "hidswitch/core/protocol/PacketFramer.hpp"
#include "hidswitch/core/protocol/RingBufferReader.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace {

using namespace hidswitch::core::protocol;
using hidswitch::util::Span;

/// A ring the test fills by hand, standing in for the buffer a DMA channel
/// writes into on the device. The capacity is a power of two, as the reader
/// requires, and small enough that wrapping is easy to provoke.
class TestRing {
public:
    static constexpr std::size_t kCapacity = 64;

    /// Appends bytes at the write position, wrapping like the hardware does.
    void write(Span<const std::byte> bytes) {
        for (const std::byte value : bytes) {
            storage_[writePosition_] = value;
            writePosition_ = (writePosition_ + 1) % kCapacity;
        }
    }

    void write(std::initializer_list<std::uint8_t> values) {
        for (const std::uint8_t value : values) {
            storage_[writePosition_] = static_cast<std::byte>(value);
            writePosition_ = (writePosition_ + 1) % kCapacity;
        }
    }

    /// Writes a complete packet, which is what a healthy link delivers.
    void writePacket(const LinkPacket& packet) {
        const PacketCodec::Frame frame = PacketCodec::encode(packet);
        write(Span<const std::byte>(frame));
    }

    [[nodiscard]] std::size_t writePosition() const { return writePosition_; }

    [[nodiscard]] Span<const std::byte> storage() const {
        return Span<const std::byte>(storage_.data(), storage_.size());
    }

private:
    std::array<std::byte, kCapacity> storage_{};
    std::size_t writePosition_ = 0;
};

/// A packet distinguishable from its neighbours, so ordering can be checked.
LinkPacket numberedPacket(std::uint8_t marker) {
    return LinkPacket::ofByte(LinkMessageType::SelectOutput, static_cast<std::byte>(marker));
}

}  // namespace

TEST_SUITE("protocol.framer") {

TEST_CASE("a ring reader wraps around its storage") {
    std::array<std::byte, 8> storage{};
    for (std::size_t index = 0; index < storage.size(); ++index) {
        storage[index] = static_cast<std::byte>(index);
    }

    RingBufferReader reader{Span<const std::byte>(storage)};
    REQUIRE(reader.isUsable());

    reader.advance(6);

    CHECK(reader.peek(0) == std::byte{6});
    CHECK(reader.peek(1) == std::byte{7});
    CHECK(reader.peek(2) == std::byte{0});
    CHECK(reader.peek(3) == std::byte{1});
}

TEST_CASE("pending bytes are counted across a wrap") {
    std::array<std::byte, 16> storage{};
    RingBufferReader reader{Span<const std::byte>(storage)};

    reader.advance(14);

    // The writer is at 2 and the reader at 14: four bytes, having wrapped.
    CHECK(reader.pendingBytes(2) == 4);
    CHECK(reader.pendingBytes(14) == 0);
}

TEST_CASE("a reader given a size that is not a power of two is unusable") {
    // Accepting it would mean wrapping with a mask that does not match the
    // buffer, corrupting every packet quietly rather than failing visibly.
    std::array<std::byte, 20> storage{};
    const RingBufferReader reader{Span<const std::byte>(storage)};

    CHECK_FALSE(reader.isUsable());
    CHECK(reader.capacity() == 0);
}

TEST_CASE("consuming copies bytes out and advances past them") {
    std::array<std::byte, 8> storage{};
    for (std::size_t index = 0; index < storage.size(); ++index) {
        storage[index] = static_cast<std::byte>(0xA0 + index);
    }

    RingBufferReader reader{Span<const std::byte>(storage)};
    reader.advance(6);

    std::array<std::byte, 4> taken{};
    reader.consumeInto(Span<std::byte>(taken));

    CHECK(taken[0] == std::byte{0xA6});
    CHECK(taken[1] == std::byte{0xA7});
    CHECK(taken[2] == std::byte{0xA0});
    CHECK(taken[3] == std::byte{0xA1});
    CHECK(reader.readPosition() == 2);
}

TEST_CASE("a clean stream yields its packets in order") {
    TestRing ring;
    PacketFramer framer{ring.storage()};

    ring.writePacket(numberedPacket(1));
    ring.writePacket(numberedPacket(2));

    const auto first = framer.nextPacket(ring.writePosition());
    REQUIRE(first.has_value());
    CHECK(first->byteAt(0) == std::byte{1});

    const auto second = framer.nextPacket(ring.writePosition());
    REQUIRE(second.has_value());
    CHECK(second->byteAt(0) == std::byte{2});

    CHECK_FALSE(framer.nextPacket(ring.writePosition()).has_value());
    CHECK(framer.acceptedPacketCount() == 2);
    CHECK(framer.discardedByteCount() == 0);
}

TEST_CASE("a partial frame is left in place until the rest arrives") {
    TestRing ring;
    PacketFramer framer{ring.storage()};

    const PacketCodec::Frame frame = PacketCodec::encode(numberedPacket(7));
    ring.write(Span<const std::byte>(frame).first(5));

    CHECK_FALSE(framer.nextPacket(ring.writePosition()).has_value());

    // Nothing was consumed, so the packet still decodes once complete.
    ring.write(Span<const std::byte>(frame).subspan(5));

    const auto completed = framer.nextPacket(ring.writePosition());
    REQUIRE(completed.has_value());
    CHECK(completed->byteAt(0) == std::byte{7});
}

TEST_CASE("leading rubbish is discarded to find the first packet") {
    // What a board sees when it starts listening partway through a
    // transmission, or after the peer resets.
    TestRing ring;
    PacketFramer framer{ring.storage()};

    ring.write({0x00, 0xFF, 0x13, 0x37, 0xAA});
    ring.writePacket(numberedPacket(3));

    const auto found = framer.nextPacket(ring.writePosition());
    REQUIRE(found.has_value());
    CHECK(found->byteAt(0) == std::byte{3});
    CHECK(framer.discardedByteCount() == 5);
}

TEST_CASE("a preamble inside a payload does not swallow the packet after it") {
    // The heart of why the framer steps forward one byte at a time. These two
    // bytes are not escaped and do occur in payloads; treating every occurrence
    // as a frame start and skipping twelve bytes would step over the genuine
    // packet that follows.
    TestRing ring;
    PacketFramer framer{ring.storage()};

    ring.write({0xAA, 0x55, 0x02, 0x00, 0x00});
    ring.writePacket(numberedPacket(9));

    const auto found = framer.nextPacket(ring.writePosition());
    REQUIRE(found.has_value());
    CHECK(found->type() == LinkMessageType::SelectOutput);
    CHECK(found->byteAt(0) == std::byte{9});
    CHECK(framer.rejectedFrameCount() >= 1);
}

TEST_CASE("a corrupted packet is skipped and the next one is still found") {
    TestRing ring;
    PacketFramer framer{ring.storage()};

    PacketCodec::Frame damaged = PacketCodec::encode(numberedPacket(4));
    damaged[PacketCodec::kPayloadOffset] ^= std::byte{0x40};
    ring.write(Span<const std::byte>(damaged));
    ring.writePacket(numberedPacket(5));

    const auto recovered = framer.nextPacket(ring.writePosition());
    REQUIRE(recovered.has_value());
    CHECK(recovered->byteAt(0) == std::byte{5});
    CHECK(framer.acceptedPacketCount() == 1);
}

TEST_CASE("a packet split across the end of the ring is reassembled") {
    // Every long-running link hits this; the buffer wraps mid-packet several
    // thousand times a second.
    TestRing ring;
    PacketFramer framer{ring.storage()};

    // Push the write position to five bytes short of the end, then ignore what
    // was written, so the next packet straddles the wrap.
    for (std::size_t index = 0; index < TestRing::kCapacity - 5; ++index) {
        ring.write({0x00});
    }
    framer.resynchronise(ring.writePosition());
    REQUIRE(ring.writePosition() == TestRing::kCapacity - 5);

    ring.writePacket(numberedPacket(6));

    const auto wrapped = framer.nextPacket(ring.writePosition());
    REQUIRE(wrapped.has_value());
    CHECK(wrapped->byteAt(0) == std::byte{6});
}

TEST_CASE("resynchronising abandons everything not yet consumed") {
    // Used when bringing the link up, so that whatever the buffer held before
    // the port was configured is not mistaken for traffic.
    TestRing ring;
    PacketFramer framer{ring.storage()};

    ring.writePacket(numberedPacket(1));
    framer.resynchronise(ring.writePosition());

    CHECK_FALSE(framer.nextPacket(ring.writePosition()).has_value());

    ring.writePacket(numberedPacket(2));

    const auto afterwards = framer.nextPacket(ring.writePosition());
    REQUIRE(afterwards.has_value());
    CHECK(afterwards->byteAt(0) == std::byte{2});
}

TEST_CASE("a framer without usable storage produces nothing") {
    const PacketFramer unconfigured;
    PacketFramer framer;

    CHECK_FALSE(framer.nextPacket(0).has_value());
    CHECK_FALSE(unconfigured.reader().isUsable());
}

TEST_CASE("counters describe what the link is doing") {
    // A rising discard count points at a cable or baud rate problem; rejected
    // frames in small numbers are normal, since the preamble occurs in
    // payloads.
    TestRing ring;
    PacketFramer framer{ring.storage()};

    ring.write({0x01, 0x02, 0x03});
    ring.writePacket(numberedPacket(1));

    REQUIRE(framer.nextPacket(ring.writePosition()).has_value());

    CHECK(framer.acceptedPacketCount() == 1);
    CHECK(framer.discardedByteCount() == 3);
    CHECK(framer.rejectedFrameCount() == 0);
}

}  // TEST_SUITE("protocol.framer")
