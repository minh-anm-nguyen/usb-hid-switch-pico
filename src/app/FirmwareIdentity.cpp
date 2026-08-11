// The record that says which build this is.
//
// Placed in the sector the memory map reserves at the end of the image, where
// the firmware reads it back at start-up and announces it to the other board.
// The board running the older build then pulls the newer image across the
// cable, which is the whole reason the version has to travel inside the image
// rather than only inside the build system.
//
// Written here rather than stamped in afterwards by a packaging tool. The
// version is known while compiling, and a value the compiler places is a value
// that cannot go missing because a post-processing step was skipped, run in the
// wrong order, or lost when someone loaded the .elf directly with a debugger.
//
// The checksum field is left at zero for the same reason it cannot be filled in
// here: it covers the finished image, which does not exist yet. Nothing depends
// on it. A firmware transfer verifies itself by comparing what arrived against
// what actually reached flash, which catches more than a stored checksum would
// — including a flash cell that refused to change.

#include "hidswitch/platform/FirmwareMetadata.hpp"

#ifndef HIDSWITCH_FIRMWARE_VERSION
#error "The build must define HIDSWITCH_FIRMWARE_VERSION"
#endif

namespace {

using hidswitch::platform::FirmwareMetadata;

/// Kept by the linker despite nothing referring to it: the record exists to be
/// read out of flash by address, not by name.
[[gnu::used, gnu::section(".section_metadata")]] const FirmwareMetadata kFirmwareIdentity{
    FirmwareMetadata::kMagic,
    HIDSWITCH_FIRMWARE_VERSION,
    0,
};

}  // namespace
