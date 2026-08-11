#!/usr/bin/env python3
"""Builds the small disk image the device presents in configuration mode.

The device has no screen, so its settings are edited from a page in a browser.
That page has to come from somewhere, and shipping it inside the firmware means
there is nothing to install, nothing to keep in step with the firmware version,
and nothing that stops working when a website goes away.

So the firmware carries a disk. When the device is put into configuration mode
it presents a few tens of kilobytes of FAT as a removable drive with one file on
it; opening that file gives a page that talks back to the device over the same
USB connection.

The image is built here rather than with the system's own formatting tools
because those differ between platforms, need administrative rights to mount
anything, and are absent on Windows entirely. A FAT12 volume with one file in
the root directory is a few dozen lines, and generating it means the build is
the same everywhere.
"""

from __future__ import annotations

import argparse
import pathlib
import struct
import sys

SECTOR_SIZE = 512
SECTORS_PER_CLUSTER = 1
RESERVED_SECTORS = 1
FAT_COUNT = 1
ROOT_ENTRY_COUNT = 16
MEDIA_DESCRIPTOR = 0xF8

# Enough for the page plus the structures around it, and a whole number of
# sectors. The firmware reports a larger capacity than this so that the
# operating system does not refuse a volume it considers too small; the extra
# reads as zeroes.
DEFAULT_IMAGE_SIZE = 64 * 1024

VOLUME_LABEL = b"HIDSWITCH  "
FILE_NAME = b"CONFIG  HTM"


def build_boot_sector(total_sectors: int, sectors_per_fat: int) -> bytes:
    """The volume's first sector, describing the shape of everything else."""
    sector = bytearray(SECTOR_SIZE)

    # A jump instruction and an identifier. Nothing ever executes this, but a
    # volume without them is rejected as unformatted.
    sector[0:3] = b"\xEB\x3C\x90"
    sector[3:11] = b"MSDOS5.0"

    struct.pack_into("<H", sector, 11, SECTOR_SIZE)
    sector[13] = SECTORS_PER_CLUSTER
    struct.pack_into("<H", sector, 14, RESERVED_SECTORS)
    sector[16] = FAT_COUNT
    struct.pack_into("<H", sector, 17, ROOT_ENTRY_COUNT)
    struct.pack_into("<H", sector, 19, total_sectors)
    sector[21] = MEDIA_DESCRIPTOR
    struct.pack_into("<H", sector, 22, sectors_per_fat)
    struct.pack_into("<H", sector, 24, 1)   # Sectors per track, unused here.
    struct.pack_into("<H", sector, 26, 1)   # Heads, likewise.

    sector[38] = 0x29                        # An extended boot record follows.
    struct.pack_into("<I", sector, 39, 0x1234_5678)
    sector[43:54] = VOLUME_LABEL
    sector[54:62] = b"FAT12   "

    # The signature every reader checks for.
    sector[510:512] = b"\x55\xAA"

    return bytes(sector)


def build_file_allocation_table(cluster_count: int, sectors_per_fat: int) -> bytes:
    """The chain of clusters the file occupies.

    FAT12 packs two entries into three bytes, which is the only awkward part:
    the even entry takes the low twelve bits and the odd entry the high twelve.
    """
    entries = [0xFF8, 0xFFF]  # Two reserved entries, then the data clusters.

    for cluster in range(2, 2 + cluster_count):
        is_last = cluster == 1 + cluster_count
        entries.append(0xFFF if is_last else cluster + 1)

    packed = bytearray()

    for index in range(0, len(entries), 2):
        low = entries[index]
        high = entries[index + 1] if index + 1 < len(entries) else 0

        packed.append(low & 0xFF)
        packed.append(((low >> 8) & 0x0F) | ((high & 0x0F) << 4))
        packed.append((high >> 4) & 0xFF)

    table = bytearray(sectors_per_fat * SECTOR_SIZE)
    table[0 : len(packed)] = packed

    return bytes(table)


def build_root_directory(file_size: int) -> bytes:
    """One volume label and one file, in the root directory."""
    directory = bytearray(ROOT_ENTRY_COUNT * 32)

    # The volume label, which is a directory entry with the label attribute.
    directory[0:11] = VOLUME_LABEL
    directory[11] = 0x08

    # The page itself, marked read-only so that a file manager does not offer
    # to save changes back to a volume that cannot accept them.
    entry = 32
    directory[entry : entry + 11] = FILE_NAME
    directory[entry + 11] = 0x01
    struct.pack_into("<H", directory, entry + 26, 2)  # First cluster.
    struct.pack_into("<I", directory, entry + 28, file_size)

    return bytes(directory)


def build_image(page: bytes, image_size: int) -> bytes:
    """Assembles the whole volume."""
    total_sectors = image_size // SECTOR_SIZE
    file_sectors = (len(page) + SECTOR_SIZE - 1) // SECTOR_SIZE

    # One FAT sector holds 341 twelve-bit entries, which is far more than a
    # volume this size can use.
    sectors_per_fat = 1

    root_sectors = (ROOT_ENTRY_COUNT * 32 + SECTOR_SIZE - 1) // SECTOR_SIZE
    data_start = RESERVED_SECTORS + FAT_COUNT * sectors_per_fat + root_sectors

    if data_start + file_sectors > total_sectors:
        raise ValueError(
            f"the page needs {file_sectors} sectors but only "
            f"{total_sectors - data_start} are available"
        )

    image = bytearray(image_size)

    def place(sector_index: int, payload: bytes) -> None:
        offset = sector_index * SECTOR_SIZE
        image[offset : offset + len(payload)] = payload

    place(0, build_boot_sector(total_sectors, sectors_per_fat))
    place(RESERVED_SECTORS, build_file_allocation_table(file_sectors, sectors_per_fat))
    place(RESERVED_SECTORS + FAT_COUNT * sectors_per_fat, build_root_directory(len(page)))
    place(data_start, page)

    return bytes(image)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("page", type=pathlib.Path, help="the configuration page to place on it")
    parser.add_argument("output", type=pathlib.Path, help="where to write the image")
    parser.add_argument(
        "--size", type=int, default=DEFAULT_IMAGE_SIZE, help="image size in bytes"
    )

    arguments = parser.parse_args()

    page = arguments.page.read_bytes()

    try:
        image = build_image(page, arguments.size)
    except ValueError as failure:
        print(f"error: {failure}", file=sys.stderr)
        return 1

    arguments.output.parent.mkdir(parents=True, exist_ok=True)
    arguments.output.write_bytes(image)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
