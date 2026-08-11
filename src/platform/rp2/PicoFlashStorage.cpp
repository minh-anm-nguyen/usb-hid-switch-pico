#include "hidswitch/platform/rp2/PicoFlashStorage.hpp"

#include "hidswitch/core/protocol/Checksum.hpp"
#include "hidswitch/platform/FirmwareMetadata.hpp"
#include "hidswitch/platform/rp2/PicoDevices.hpp"

#include <hardware/flash.h>
#include <hardware/regs/addressmap.h>

#include <array>
#include <cstring>

// Defined by the linker script. Their addresses are the region starts; the
// objects themselves do not exist and must never be read as values.
extern "C" {
extern const std::uint8_t hidswitchFirmwareImageStart[];
extern const std::uint8_t hidswitchSettingsStart[];
extern const std::uint8_t hidswitchDiskImageStart[];
extern const std::uint8_t hidswitchFirmwareMetadataStart[];
}

namespace hidswitch::platform {

FirmwareMetadata runningFirmwareMetadata() noexcept {
    FirmwareMetadata metadata{};
    std::memcpy(&metadata, hidswitchFirmwareMetadataStart, sizeof(metadata));
    return metadata;
}

}  // namespace hidswitch::platform

namespace hidswitch::platform::rp2 {

namespace flashLayout {

const std::uint8_t* imageStart() noexcept {
    return hidswitchFirmwareImageStart;
}

const std::uint8_t* settingsStart() noexcept {
    return hidswitchSettingsStart;
}

const std::uint8_t* diskImageStart() noexcept {
    return hidswitchDiskImageStart;
}

}  // namespace flashLayout

namespace {

/// Converts a pointer in the memory-mapped flash window into the offset the
/// erase and program routines take, which count from the start of the device
/// rather than from where it appears in the address space.
[[nodiscard]] std::uint32_t toFlashOffset(const std::uint8_t* address) noexcept {
    return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(address) - XIP_BASE);
}

/// Erases a sector and programs one page at its start.
///
/// Interrupts are off throughout. The flash is read through a cache that is
/// bypassed while it is being written, so any code that runs in that window
/// must already be in RAM — and interrupt handlers are not.
void eraseSectorAndProgramPage(std::uint32_t offset, const std::uint8_t* page) noexcept {
    const InterruptGuard guard;

    flash_range_erase(offset, flashLayout::kSectorSize);
    flash_range_program(offset, page, flashLayout::kPageSize);
}

}  // namespace

bool PicoSettingsStore::read(util::Span<std::byte> destination) const {
    if (destination.size() > flashLayout::kSectorSize) {
        return false;
    }

    // Flash is memory-mapped, so reading it is an ordinary copy. An erased
    // sector reads as every bit set, which the repository's checks reject.
    std::memcpy(destination.data(), flashLayout::settingsStart(), destination.size());

    return true;
}

bool PicoSettingsStore::write(util::Span<const std::byte> source) {
    if (source.size() > flashLayout::kPageSize) {
        return false;
    }

    // The part cannot program less than a page, so the settings are padded out
    // to one. Zeroes rather than leftovers, so that two devices with identical
    // settings hold identical bytes.
    std::array<std::uint8_t, flashLayout::kPageSize> page{};
    std::memcpy(page.data(), source.data(), source.size());

    eraseSectorAndProgramPage(toFlashOffset(flashLayout::settingsStart()), page.data());

    return true;
}

bool PicoSettingsStore::erase() {
    const InterruptGuard guard;

    flash_range_erase(toFlashOffset(flashLayout::settingsStart()), flashLayout::kSectorSize);

    return true;
}

std::uint32_t PicoFirmwareImageStore::imageSize() const noexcept {
    return flashLayout::kImageSize;
}

std::uint32_t PicoFirmwareImageStore::readWord(std::uint32_t address) const noexcept {
    if (address + sizeof(std::uint32_t) > flashLayout::kImageSize) {
        return 0;
    }

    // Copied rather than dereferenced through a cast, because the address is
    // only word-aligned by convention and an unaligned load faults on this core.
    std::uint32_t value = 0;
    std::memcpy(&value, flashLayout::imageStart() + address, sizeof(value));

    return value;
}

bool PicoFirmwareImageStore::writePage(std::uint32_t address,
                                       util::Span<const std::byte> page) noexcept {
    if (page.size() != flashLayout::kPageSize) {
        return false;
    }

    if (address % flashLayout::kPageSize != 0 ||
        address + flashLayout::kPageSize > flashLayout::kImageSize) {
        return false;
    }

    const std::uint32_t offset = toFlashOffset(flashLayout::imageStart()) + address;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(page.data());

    const InterruptGuard guard;

    // Erasing is only possible a whole sector at a time, so the sector is
    // erased when its first page arrives and the remaining pages are programmed
    // into the space that erase left. This depends on the pages arriving in
    // order, which the transfer guarantees by asking for them in order.
    if (address % flashLayout::kSectorSize == 0) {
        flash_range_erase(offset, flashLayout::kSectorSize);
    }

    flash_range_program(offset, bytes, flashLayout::kPageSize);

    return true;
}

std::uint32_t PicoFirmwareImageStore::checksumOfStoredImage() const noexcept {
    const auto* bytes = reinterpret_cast<const std::byte*>(flashLayout::imageStart());

    return core::protocol::crc32(util::Span<const std::byte>(bytes, flashLayout::kImageSize));
}

bool PicoFirmwareImageStore::invalidate() noexcept {
    const InterruptGuard guard;

    // Destroys the second stage bootloader, which sits in the first sector. The
    // chip's boot ROM finds nothing to start and falls back to presenting
    // itself as a disk drive, so the device can be recovered by copying a
    // firmware file onto it.
    flash_range_erase(toFlashOffset(flashLayout::imageStart()), flashLayout::kSectorSize);

    return true;
}

}  // namespace hidswitch::platform::rp2
