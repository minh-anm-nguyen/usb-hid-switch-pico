#include "hidswitch/usb/ConfigurationDisk.hpp"

#include "hidswitch/platform/rp2/PicoFlashStorage.hpp"
#include "hidswitch/usb/UsbDescriptors.hpp"

#include <tusb.h>

#include <cstring>

namespace hidswitch::usb {

namespace {

/// The size the volume claims to be, in sectors.
///
/// Larger than the image actually stored, because operating systems refuse to
/// mount a removable volume they consider implausibly small, and because the
/// firmware image written through this interface is larger than the page. Reads
/// beyond what is really there answer with zeroes.
constexpr std::uint32_t kReportedSectorCount = 4096;

/// Sectors that hold the real image. Everything past this reads as zeroes.
constexpr std::uint32_t kStoredSectorCount = 128;

constexpr std::uint16_t kSectorSize = 512;

/// Recognises a block of the format the chip's own bootloader accepts, which is
/// what a firmware file dragged onto the volume is made of. Each block is one
/// sector and carries 256 bytes of payload wrapped in three magic values.
struct Uf2Block {
    std::uint32_t magicStart0;
    std::uint32_t magicStart1;
    std::uint32_t flags;
    std::uint32_t targetAddress;
    std::uint32_t payloadSize;
    std::uint32_t blockNumber;
    std::uint32_t blockCount;
    std::uint32_t fileSize;
    std::uint8_t payload[476];
    std::uint32_t magicEnd;
};

static_assert(sizeof(Uf2Block) == kSectorSize, "a block is exactly one sector");

constexpr std::uint32_t kUf2MagicStart0 = 0x0A32'4655;
constexpr std::uint32_t kUf2MagicStart1 = 0x9E5D'5157;
constexpr std::uint32_t kUf2MagicEnd = 0x0AB1'6F30;

/// Bytes of payload per block, which is also the flash page size.
constexpr std::uint32_t kUf2PayloadSize = 256;

IFirmwareInstallListener* installListener = nullptr;

}  // namespace

void ConfigurationDisk::setInstallListener(IFirmwareInstallListener* listener) noexcept {
    installListener = listener;
}

}  // namespace hidswitch::usb

// Defined by the assembly file that includes the built image.
extern "C" {
extern const std::uint8_t hidswitchDiskImageBegin[];
}

// The stack's mass storage callbacks.

extern "C" {

void tud_msc_inquiry_cb(std::uint8_t /*lun*/, std::uint8_t vendorId[8], std::uint8_t productId[16],
                        std::uint8_t productRevision[4]) {
    // Padded with spaces rather than terminated, which is what the standard
    // asks for and what stops a file manager showing trailing rubbish.
    std::memcpy(vendorId, "HIDSwtch", 8);
    std::memcpy(productId, "Settings        ", 16);
    std::memcpy(productRevision, "1.0 ", 4);
}

bool tud_msc_test_unit_ready_cb(std::uint8_t /*lun*/) {
    return true;
}

void tud_msc_capacity_cb(std::uint8_t /*lun*/, std::uint32_t* blockCount,
                         std::uint16_t* blockSize) {
    using namespace hidswitch::usb;

    *blockCount = kReportedSectorCount;
    *blockSize = kSectorSize;
}

bool tud_msc_start_stop_cb(std::uint8_t /*lun*/, std::uint8_t /*powerCondition*/, bool /*start*/,
                           bool /*loadEject*/) {
    return true;
}

bool tud_msc_is_writable_cb(std::uint8_t /*lun*/) {
    // Writable, because that is how firmware is installed: a file is copied
    // onto the volume and recognised on the way past.
    return true;
}

std::int32_t tud_msc_read10_cb(std::uint8_t /*lun*/, std::uint32_t sector, std::uint32_t offset,
                               void* buffer, std::uint32_t length) {
    using namespace hidswitch::usb;

    if (sector >= kReportedSectorCount) {
        return -1;
    }

    if (sector >= kStoredSectorCount) {
        // Past the real image. Zeroes rather than a refusal, because the
        // operating system reads the whole declared capacity while examining
        // the volume and a refusal reads as a failing disk.
        std::memset(buffer, 0, length);
        return static_cast<std::int32_t>(length);
    }

    std::memcpy(buffer, hidswitchDiskImageBegin + sector * kSectorSize + offset, length);

    return static_cast<std::int32_t>(length);
}

std::int32_t tud_msc_write10_cb(std::uint8_t /*lun*/, std::uint32_t sector, std::uint32_t /*offset*/,
                                std::uint8_t* buffer, std::uint32_t length) {
    using namespace hidswitch::usb;

    if (sector >= kReportedSectorCount) {
        return -1;
    }

    // Anything that is not a firmware block is accepted and discarded. An
    // operating system writes to a volume for its own reasons — an index, a
    // recycle bin — and refusing those writes makes it report the disk as
    // broken.
    if (length < sizeof(Uf2Block) || installListener == nullptr) {
        return static_cast<std::int32_t>(length);
    }

    Uf2Block block{};
    std::memcpy(&block, buffer, sizeof(block));

    const bool isFirmwareBlock = block.magicStart0 == kUf2MagicStart0 &&
                                 block.magicStart1 == kUf2MagicStart1 &&
                                 block.magicEnd == kUf2MagicEnd;

    if (!isFirmwareBlock) {
        return static_cast<std::int32_t>(length);
    }

    installListener->onFirmwareBlockReceived(
        block.blockNumber, block.blockCount,
        hidswitch::util::Span<const std::byte>(
            reinterpret_cast<const std::byte*>(block.payload), kUf2PayloadSize));

    return static_cast<std::int32_t>(length);
}

std::int32_t tud_msc_scsi_cb(std::uint8_t lun, const std::uint8_t /*command*/[16], void* /*buffer*/,
                             std::uint16_t /*bufferSize*/) {
    // Everything beyond reading, writing and reporting a capacity is refused.
    // This is a volume with one file on it, not a disk, and the fewer commands
    // it answers the less there is to get wrong.
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);

    return -1;
}

}  // extern "C"
