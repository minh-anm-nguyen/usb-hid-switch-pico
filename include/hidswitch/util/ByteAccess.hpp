#pragma once

#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace hidswitch::util {

/// Reads and writes multi-byte integers inside byte buffers.
///
/// Serial packets, HID reports and flash records all describe their fields as
/// byte offsets, and those offsets carry no alignment guarantee. Casting the
/// buffer to a pointer-to-integer and dereferencing it — the usual shortcut —
/// is undefined behaviour twice over: it breaks strict aliasing, and on a
/// Cortex-M0+ an unaligned word load faults outright. Assembling the value byte
/// by byte is correct in both respects, and compiles down to the same single
/// instruction wherever the hardware actually permits one.
///
/// The wire format is little-endian everywhere, matching both the RP2 parts and
/// the hosts on the other end of the cable. Stating it explicitly is what keeps
/// the format independent of whatever the compiler happens to do.

/// Reads an integer of type `Integer` stored little-endian at `offset`.
/// Returns zero when the buffer is too short to hold the whole value, so a
/// truncated report yields a defined result instead of reading past the end.
template <typename Integer>
[[nodiscard]] Integer readLittleEndian(Span<const std::byte> buffer, std::size_t offset) noexcept {
    static_assert(std::is_integral_v<Integer>, "readLittleEndian handles integer types");

    if (offset + sizeof(Integer) > buffer.size()) {
        return Integer{0};
    }

    std::make_unsigned_t<Integer> assembled{0};

    for (std::size_t index = 0; index < sizeof(Integer); ++index) {
        const auto byteValue = static_cast<std::make_unsigned_t<Integer>>(buffer[offset + index]);
        assembled = static_cast<std::make_unsigned_t<Integer>>(assembled |
                                                              (byteValue << (8U * index)));
    }

    return static_cast<Integer>(assembled);
}

/// Writes `value` little-endian at `offset`. Writes nothing when the buffer is
/// too short.
template <typename Integer>
void writeLittleEndian(Span<std::byte> buffer, std::size_t offset, Integer value) noexcept {
    static_assert(std::is_integral_v<Integer>, "writeLittleEndian handles integer types");

    if (offset + sizeof(Integer) > buffer.size()) {
        return;
    }

    const auto bits = static_cast<std::make_unsigned_t<Integer>>(value);

    for (std::size_t index = 0; index < sizeof(Integer); ++index) {
        buffer[offset + index] = static_cast<std::byte>((bits >> (8U * index)) & 0xFFU);
    }
}

/// Copies a trivially copyable object into a byte buffer at `offset`.
/// Structures crossing the serial link are declared with a fixed layout, so a
/// plain byte copy is the whole of the encoding.
template <typename Trivial>
bool writeObject(Span<std::byte> buffer, std::size_t offset, const Trivial& object) noexcept {
    static_assert(std::is_trivially_copyable_v<Trivial>, "only trivially copyable objects");

    if (offset + sizeof(Trivial) > buffer.size()) {
        return false;
    }

    std::memcpy(buffer.data() + offset, &object, sizeof(Trivial));
    return true;
}

/// Reconstructs a trivially copyable object from a byte buffer at `offset`.
/// Leaves `object` untouched and returns false when the buffer is too short.
template <typename Trivial>
bool readObject(Span<const std::byte> buffer, std::size_t offset, Trivial& object) noexcept {
    static_assert(std::is_trivially_copyable_v<Trivial>, "only trivially copyable objects");

    if (offset + sizeof(Trivial) > buffer.size()) {
        return false;
    }

    std::memcpy(&object, buffer.data() + offset, sizeof(Trivial));
    return true;
}

}  // namespace hidswitch::util
