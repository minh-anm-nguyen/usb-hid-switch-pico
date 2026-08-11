#pragma once

#include <cstdint>
#include <type_traits>

namespace hidswitch::platform {

/// What the image says about itself.
///
/// Written into a reserved sector at the end of the image after linking, by the
/// packaging tool, because neither value can be known while the image is still
/// being built: the checksum covers the finished binary, and the version has to
/// travel with it rather than being compiled in twice.
///
/// The two boards exchange the version in their heartbeats, which is how the
/// one running the older build knows to pull the newer image across.
///
/// Every field is four bytes so the record has no padding. The packaging tool
/// writes it byte for byte, and a hole the compiler inserted would be a hole
/// the tool did not know to leave.
struct FirmwareMetadata {
    /// Marks the sector as holding a real record rather than erased flash.
    static constexpr std::uint32_t kMagic = 0x53574656;

    std::uint32_t magic;

    /// Encoded as major times one thousand plus minor, so that ordinary
    /// comparison orders releases correctly.
    std::uint32_t version;

    /// Of the image as a whole, as the packaging tool computed it.
    std::uint32_t checksum;

    [[nodiscard]] constexpr bool isPresent() const noexcept { return magic == kMagic; }
};

static_assert(sizeof(FirmwareMetadata) == 12, "the record layout is the packaging tool's output");
static_assert(std::is_trivially_copyable_v<FirmwareMetadata>);

/// The record belonging to the image that is currently running.
///
/// Reads erased flash — every bit set — on an image the packaging tool never
/// processed, which isPresent() reports as absent rather than as a version
/// number of four billion.
///
/// Returned by value rather than by reference. The record lives at an address
/// the linker chose for a region, not for an object of this type, so reading it
/// through a pointer of this type would assume an alignment nothing guarantees.
/// Twelve bytes are cheaper to copy than that assumption is to get wrong.
[[nodiscard]] FirmwareMetadata runningFirmwareMetadata() noexcept;

}  // namespace hidswitch::platform
