// Guards the assumptions that let the host build stand in for the target.
//
// The core layer is written once and compiled twice: natively here, and for a
// 32-bit Arm microcontroller in the firmware build. That only proves anything
// as long as both compilers agree about the properties the core actually relies
// on — the width of the fixed-size integer types it uses on the wire, the
// language level, and two's complement signed arithmetic. A host toolchain that
// disagreed would let the suite pass while the firmware misbehaved, so the
// assumptions are checked rather than assumed.

#include <doctest.h>

#include <climits>
#include <cstddef>
#include <cstdint>
#include <type_traits>

TEST_SUITE("build.environment") {

TEST_CASE("the compiler is running in C++17 mode") {
    // The core uses if constexpr, structured bindings, inline variables and
    // fold expressions throughout; none of them survive a downgrade.
    static_assert(__cplusplus >= 201703L, "C++17 or newer is required");
    CHECK(__cplusplus >= 201703L);
}

TEST_CASE("fixed-width integer types have their nominal widths") {
    // Serial packets and HID reports are laid out in bytes, so these widths are
    // part of the wire format rather than an implementation detail.
    static_assert(CHAR_BIT == 8, "a byte must be eight bits");

    CHECK(sizeof(std::uint8_t) == 1);
    CHECK(sizeof(std::uint16_t) == 2);
    CHECK(sizeof(std::uint32_t) == 4);
    CHECK(sizeof(std::uint64_t) == 8);
    CHECK(sizeof(std::int8_t) == 1);
    CHECK(sizeof(std::int16_t) == 2);
    CHECK(sizeof(std::int32_t) == 4);
}

TEST_CASE("std::byte is a distinct one-byte type") {
    // Raw buffers are typed as std::byte so that they cannot be used in
    // arithmetic by accident.
    static_assert(sizeof(std::byte) == 1, "std::byte must occupy one byte");
    static_assert(!std::is_integral_v<std::byte>, "std::byte must not be an integer type");
    CHECK(sizeof(std::byte) == 1);
}

TEST_CASE("signed integers use two's complement representation") {
    // Sign extension when pulling values out of HID reports depends on this.
    CHECK(static_cast<std::int8_t>(0xFF) == -1);
    CHECK(static_cast<std::int16_t>(0xFFFF) == -1);
    CHECK(static_cast<std::int32_t>(0xFFFFFFFFU) == -1);
}

TEST_CASE("right shift of a signed value propagates the sign bit") {
    // Implementation-defined by the standard, but guaranteed by both GCC and
    // Clang, and relied on when scaling pointer coordinates between screens.
    CHECK((-8 >> 1) == -4);
    CHECK((-1 >> 8) == -1);
}

}  // TEST_SUITE("build.environment")
