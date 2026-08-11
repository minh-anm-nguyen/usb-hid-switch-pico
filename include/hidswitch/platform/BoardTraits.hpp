#pragma once

#include <cstdint>
#include <string_view>
#include <type_traits>

namespace hidswitch::platform {

/// Everything that differs between the two supported chips.
///
/// Gathered into traits types rather than scattered as preprocessor branches,
/// so that the difference between the parts is visible in one place and the
/// code that depends on it reads as ordinary C++. Where a decision genuinely
/// has to be made at compile time it is made with `if constexpr` on these
/// values, which the compiler folds away exactly as a preprocessor branch would
/// while still type-checking both sides.

/// The RP2040: two Cortex-M0+ cores, no floating-point unit, no divider.
struct Rp2040Traits {
    static constexpr std::string_view kChipName = "RP2040";

    /// The PIO USB implementation needs a system clock that is a multiple of
    /// 12 MHz, because it generates full-speed USB timing by dividing it. The
    /// part's default of 125 MHz is not, so it is moved to 120.
    static constexpr std::uint32_t kSystemClockKilohertz = 120'000;

    static constexpr std::size_t kFlashPageSize = 256;
    static constexpr std::size_t kFlashSectorSize = 4096;

    /// True when the core has hardware support for atomic read-modify-write.
    /// It does not, which is why the cross-core timestamp is a plain aligned
    /// word written by one core and read by the other.
    static constexpr bool kHasAtomicReadModifyWrite = false;
};

/// The RP2350: faster cores, more memory, and hardware the RP2040 lacks.
struct Rp2350Traits {
    static constexpr std::string_view kChipName = "RP2350";

    /// Also a multiple of 12 MHz, for the same reason. The part's default of
    /// 150 MHz is not one.
    static constexpr std::uint32_t kSystemClockKilohertz = 144'000;

    static constexpr std::size_t kFlashPageSize = 256;
    static constexpr std::size_t kFlashSectorSize = 4096;

    static constexpr bool kHasAtomicReadModifyWrite = true;
};

// Selected by the build, which defines exactly one of these to 1. Stated as a
// pair rather than a single symbol so that a build that forgets to define them
// fails here rather than silently choosing a default.
#if !defined(HIDSWITCH_CHIP_RP2040) || !defined(HIDSWITCH_CHIP_RP2350)
#error "The build must define both HIDSWITCH_CHIP_RP2040 and HIDSWITCH_CHIP_RP2350"
#endif

#if HIDSWITCH_CHIP_RP2350
using ActiveBoardTraits = Rp2350Traits;
#else
using ActiveBoardTraits = Rp2040Traits;
#endif

static_assert(ActiveBoardTraits::kSystemClockKilohertz % 12'000 == 0,
              "the PIO USB implementation needs a system clock that is a multiple of 12 MHz");

}  // namespace hidswitch::platform
