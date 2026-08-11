#pragma once

#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace hidswitch::core::protocol {

namespace detail {

/// The reflected form of the IEEE 802.3 generator polynomial, which is the one
/// every CRC-32 in this project must agree on: the value stored beside a
/// firmware image is checked by an external tool, and the value exchanged
/// between the two boards is checked by the other board's implementation.
inline constexpr std::uint32_t kCrc32Polynomial = 0xEDB88320U;

/// Builds the byte-at-a-time lookup table.
///
/// The table is a thousand bytes of pure derivation — every entry follows from
/// the polynomial by the same eight-step reduction. Writing it out as literals,
/// as the C original did, means a kilobyte of magic numbers that nobody can
/// review and that silently disagrees with the polynomial if either is ever
/// edited. Deriving it in a constexpr function costs nothing at run time: the
/// result is computed during compilation and lands in flash as plain data.
[[nodiscard]] constexpr std::array<std::uint32_t, 256> makeCrc32Table() noexcept {
    std::array<std::uint32_t, 256> table{};

    for (std::uint32_t entry = 0; entry < 256U; ++entry) {
        std::uint32_t remainder = entry;

        for (int step = 0; step < 8; ++step) {
            const bool lowestBitSet = (remainder & 1U) != 0U;
            remainder >>= 1U;

            if (lowestBitSet) {
                remainder ^= kCrc32Polynomial;
            }
        }

        table[entry] = remainder;
    }

    return table;
}

inline constexpr std::array<std::uint32_t, 256> kCrc32Table = makeCrc32Table();

}  // namespace detail

/// An incremental CRC-32 over a byte stream.
///
/// Two of the places this is needed cannot hold the whole input in memory at
/// once: a firmware image arrives over the serial link four bytes per packet,
/// and over USB mass storage one 256-byte page at a time. So the running state
/// is exposed and can be resumed, rather than the checksum being available only
/// as a single call over a complete buffer.
class Crc32 {
public:
    /// The conventional starting state. All bits set, so that leading zero
    /// bytes still change the result.
    static constexpr std::uint32_t kInitialState = 0xFFFFFFFFU;

    constexpr Crc32() noexcept = default;

    /// Continues a checksum whose intermediate state was stored elsewhere —
    /// carried across a reboot, or kept in a transfer's own record.
    [[nodiscard]] static constexpr Crc32 resumeFrom(std::uint32_t state) noexcept {
        Crc32 resumed;
        resumed.state_ = state;
        return resumed;
    }

    /// Folds one byte into the running checksum.
    constexpr void update(std::byte value) noexcept {
        const auto index = static_cast<std::uint8_t>(static_cast<std::uint32_t>(value) ^ state_);
        state_ = detail::kCrc32Table[index] ^ (state_ >> 8U);
    }

    /// Folds a whole buffer into the running checksum.
    void update(util::Span<const std::byte> data) noexcept;

    /// The finished checksum. The final complement is part of the standard
    /// definition, so this is what an outside tool computes for the same input.
    [[nodiscard]] constexpr std::uint32_t digest() const noexcept { return ~state_; }

    /// The un-complemented intermediate state, for storing and resuming.
    [[nodiscard]] constexpr std::uint32_t state() const noexcept { return state_; }

    /// Returns to the starting state, discarding everything folded in so far.
    constexpr void reset() noexcept { state_ = kInitialState; }

private:
    std::uint32_t state_ = kInitialState;
};

/// The CRC-32 of a complete buffer, for the callers that do have it all at once.
[[nodiscard]] std::uint32_t crc32(util::Span<const std::byte> data) noexcept;

/// The one-byte checksum carried by every packet on the board-to-board link.
///
/// A parity byte catches far less than a CRC would, but it is not doing the
/// same job: framing errors on that link show up as a lost preamble rather than
/// as flipped bits, the payload is eight bytes long, and the packet rate is
/// high enough that the cost of the check is on the critical path. The format
/// is also fixed by compatibility with the boards already in the field.
[[nodiscard]] constexpr std::byte xorChecksum(util::Span<const std::byte> data) noexcept {
    auto accumulated = std::byte{0};

    for (const std::byte value : data) {
        accumulated ^= value;
    }

    return accumulated;
}

}  // namespace hidswitch::core::protocol
