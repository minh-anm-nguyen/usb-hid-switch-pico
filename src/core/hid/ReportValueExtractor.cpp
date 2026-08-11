#include "hidswitch/core/hid/ReportValueExtractor.hpp"

namespace hidswitch::core::hid {

namespace {

/// Widest field that fits the return type. Descriptors do declare wider ones —
/// an N-key rollover bitmap is hundreds of bits — but those are read by
/// collectSetUsages(), not as a number.
constexpr std::uint16_t kMaximumValueBits = 32;

/// A mask of the low `bits` bits, handling the full width without the
/// shift-by-32 that would be undefined.
[[nodiscard]] constexpr std::uint32_t lowBitMask(std::uint16_t bits) noexcept {
    if (bits >= kMaximumValueBits) {
        return ~std::uint32_t{0};
    }

    return (std::uint32_t{1} << bits) - 1U;
}

}  // namespace

std::uint32_t readUnsignedValue(util::Span<const std::byte> reportBody,
                                const ReportValueLocation& location) noexcept {
    if (!location.isPresent || location.bitCount == 0 || location.bitCount > kMaximumValueBits) {
        return 0;
    }

    std::uint32_t assembled = 0;
    std::uint16_t bitsGathered = 0;
    std::size_t byteIndex = location.bitOffset / 8U;
    std::uint8_t bitWithinByte = static_cast<std::uint8_t>(location.bitOffset % 8U);

    while (bitsGathered < location.bitCount) {
        if (byteIndex >= reportBody.size()) {
            // The report is shorter than the descriptor promised. The bits that
            // did arrive are kept and the rest read as zero, which is both safe
            // and the least surprising reading of a truncated report.
            break;
        }

        const auto sourceByte = static_cast<std::uint32_t>(reportBody[byteIndex]);
        assembled |= (sourceByte >> bitWithinByte) << bitsGathered;

        bitsGathered = static_cast<std::uint16_t>(bitsGathered + (8U - bitWithinByte));
        ++byteIndex;
        bitWithinByte = 0;
    }

    return assembled & lowBitMask(location.bitCount);
}

std::int32_t readSignedValue(util::Span<const std::byte> reportBody,
                             const ReportValueLocation& location) noexcept {
    const std::uint32_t raw = readUnsignedValue(reportBody, location);

    if (location.bitCount == 0 || location.bitCount >= kMaximumValueBits) {
        return static_cast<std::int32_t>(raw);
    }

    const std::uint32_t signBit = std::uint32_t{1} << (location.bitCount - 1U);

    if ((raw & signBit) == 0) {
        return static_cast<std::int32_t>(raw);
    }

    // Set every bit above the field's declared width. The conversion back to a
    // signed type relies on two's complement representation, which the build
    // environment test pins down.
    return static_cast<std::int32_t>(raw | ~lowBitMask(location.bitCount));
}

std::int32_t readValue(util::Span<const std::byte> reportBody,
                       const ReportValueLocation& location) noexcept {
    if (location.isSigned) {
        return readSignedValue(reportBody, location);
    }

    return static_cast<std::int32_t>(readUnsignedValue(reportBody, location));
}

std::size_t collectSetUsages(util::Span<const std::byte> reportBody,
                             const ReportValueLocation& location, std::uint32_t firstUsage,
                             util::Span<std::uint8_t> destination) noexcept {
    if (!location.isPresent || destination.empty()) {
        return 0;
    }

    std::size_t written = 0;

    for (std::uint16_t bit = 0; bit < location.bitCount; ++bit) {
        if (written == destination.size()) {
            break;
        }

        const std::size_t absoluteBit = static_cast<std::size_t>(location.bitOffset) + bit;
        const std::size_t byteIndex = absoluteBit / 8U;

        if (byteIndex >= reportBody.size()) {
            break;
        }

        const auto mask = static_cast<std::uint8_t>(1U << (absoluteBit % 8U));

        if ((static_cast<std::uint8_t>(reportBody[byteIndex]) & mask) == 0) {
            continue;
        }

        const std::uint32_t usage = firstUsage + bit;

        // Usage zero on the keyboard page is the code for "no key", so a set
        // bit at that position reports nothing. Writing it out would consume a
        // slot in the destination that a real key then could not use.
        if (usage == 0) {
            continue;
        }

        // Keycodes travel as single bytes in the outgoing report, so a bitmap
        // claiming usages beyond that range has nothing representable to
        // contribute.
        if (usage > 0xFFU) {
            continue;
        }

        destination[written++] = static_cast<std::uint8_t>(usage);
    }

    return written;
}

}  // namespace hidswitch::core::hid
