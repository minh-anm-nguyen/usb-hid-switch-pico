#pragma once

#include "hidswitch/core/hid/HidInterfaceProfile.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>

namespace hidswitch::core::hid {

/// Pulls values out of a HID report body.
///
/// A report is a bit stream, not a structure. Fields start at arbitrary bit
/// positions, run to arbitrary widths, and straddle byte boundaries freely — a
/// three-bit button group at bit 5 and a twelve-bit axis at bit 8 are both
/// ordinary. Everything here is therefore shift-and-mask work, and the details
/// that matter are the ones easy to get subtly wrong:
///
///   * **Bounds.** The length of an arriving report is decided by the device,
///     not by its descriptor, and the two disagree more often than one would
///     hope. Reading past the end of a short report must be impossible, so bits
///     beyond it read as zero rather than as whatever follows in memory.
///
///   * **Signedness.** Whether a value is signed is a property of the field,
///     recorded when the descriptor was read. Sign-extending unconditionally
///     turns a button byte with its top bit set into a negative number, and an
///     absolute coordinate above half scale into a coordinate off the left of
///     the screen.
///
///   * **Width.** A thirty-two bit field cannot be masked with `(1 << 32) - 1`;
///     that shift is undefined, and on Arm it produces the value one. The full
///     width is handled as its own case.
///
/// Offsets are relative to the report body — the report ID byte, where there is
/// one, has already been stripped.

/// Reads `location` as an unsigned value. Absent fields, zero widths and widths
/// beyond thirty-two bits all read as zero.
[[nodiscard]] std::uint32_t readUnsignedValue(util::Span<const std::byte> reportBody,
                                              const ReportValueLocation& location) noexcept;

/// Reads `location` and sign-extends it from its declared width.
[[nodiscard]] std::int32_t readSignedValue(util::Span<const std::byte> reportBody,
                                           const ReportValueLocation& location) noexcept;

/// Reads `location`, sign-extending it only if the descriptor said it is
/// signed. This is what callers holding a profile should use.
[[nodiscard]] std::int32_t readValue(util::Span<const std::byte> reportBody,
                                     const ReportValueLocation& location) noexcept;

/// Walks a bitmap field and writes out the usage code of every bit that is set.
///
/// This is how an N-key rollover keyboard is read: one bit per key, with bit
/// position `n` standing for usage `firstUsage + n`. Writing stops when
/// `destination` is full, so a report with more keys held than the outgoing
/// report can carry is truncated rather than overflowing — which is also what a
/// keyboard's own firmware does.
///
/// Usage zero is skipped: on the keyboard page it is the code meaning "no key",
/// so a bit set there reports nothing and must not consume a destination slot
/// that a real key needs.
///
/// Returns how many usages were written.
[[nodiscard]] std::size_t collectSetUsages(util::Span<const std::byte> reportBody,
                                           const ReportValueLocation& location,
                                           std::uint32_t firstUsage,
                                           util::Span<std::uint8_t> destination) noexcept;

}  // namespace hidswitch::core::hid
