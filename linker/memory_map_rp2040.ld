/* Flash and memory layout for the RP2040 build.
 *
 * Based on the Raspberry Pi Pico SDK's own copy-to-RAM script, with four
 * regions of the firmware's own added. The whole program is copied into RAM at
 * start-up and runs from there, which is not an optimisation: the firmware
 * rewrites its own flash while running, and code executing from flash cannot
 * survive that.
 *
 * The 2 MB of flash is divided as follows.
 *
 *     0        188k   executable
 *     188k     252k   configuration page served over USB mass storage
 *     252k     256k   image metadata: version and checksum
 *     ...
 *     2044k    2048k  saved settings
 *
 * The first 256 kB is what a firmware transfer copies from one board to the
 * other, which is why the metadata sits at the end of it: the checksum arrives
 * last, after everything it covers.
 *
 * The settings live at the very end of flash, as far from the image as
 * possible, so that writing one cannot disturb the other and so that they
 * survive a firmware update untouched.
 */

__EXECUTABLE_LEN = 188k;
__DISK_IMAGE_LEN = 64k;
__METADATA_LEN = 4k;
__TOTAL_IMAGE_LEN = 256k;

__FLASH_TOTAL_LEN = 2048k;
__SETTINGS_LEN = 4k;

MEMORY
{
    FLASH(rx) : ORIGIN = 0x10000000, LENGTH = __EXECUTABLE_LEN
    DISK_IMAGE(rw) : ORIGIN = 0x10000000 + __EXECUTABLE_LEN, LENGTH = __DISK_IMAGE_LEN
    FW_METADATA(rw) : ORIGIN = 0x10000000 + (__TOTAL_IMAGE_LEN - __METADATA_LEN), LENGTH = __METADATA_LEN

    SETTINGS(rw) : ORIGIN = 0x10000000 + (__FLASH_TOTAL_LEN - __SETTINGS_LEN), LENGTH = __SETTINGS_LEN

    RAM(rwx) : ORIGIN = 0x20000000, LENGTH = 256k
    SCRATCH_X(rwx) : ORIGIN = 0x20040000, LENGTH = 4k
    SCRATCH_Y(rwx) : ORIGIN = 0x20041000, LENGTH = 4k
}

PROVIDE(hidswitchFirmwareMetadata = ORIGIN(FW_METADATA));

ENTRY(_entry_point)

SECTIONS
{
    /* The second stage bootloader is prepended to the image. It must be exactly
       256 bytes and is checksummed by the chip's boot ROM. */

    .flash_begin : {
        hidswitchFirmwareImageStart = .;
        __flash_binary_start = .;
    } > FLASH

    .boot2 : {
        __boot2_start__ = .;
        KEEP (*(.boot2))
        __boot2_end__ = .;
    } > FLASH

    ASSERT(__boot2_end__ - __boot2_start__ == 256,
        "ERROR: the second stage bootloader must be exactly 256 bytes")

    .flashtext : {
        __logical_binary_start = .;
        KEEP (*(.vectors))
        KEEP (*(.binary_info_header))
        __binary_info_header_end = .;
        KEEP (*(.reset))
    } > FLASH

    .rodata : {
        /* Only data explicitly marked as belonging in flash stays there. The
           rest is pulled into RAM with everything else, so that no read can
           reach flash while flash is being written. */
        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.flashdata*)))
        . = ALIGN(4);
    } > FLASH

    .ARM.extab : {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } > FLASH

    __exidx_start = .;
    .ARM.exidx : {
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
    } > FLASH
    __exidx_end = .;

    . = ALIGN(4);
    __binary_info_start = .;
    .binary_info : {
        KEEP(*(.binary_info.keep.*))
        *(.binary_info.*)
    } > FLASH
    __binary_info_end = .;
    . = ALIGN(4);

    /* The vector table goes first in RAM, to avoid a large alignment hole. */
    .ram_vector_table (NOLOAD) : {
        *(.ram_vector_table)
    } > RAM

    .text : {
        __ram_text_start__ = .;
        *(.init)
        *(.text*)
        *(.fini)

        *crtbegin.o(.ctors)
        *crtbegin?.o(.ctors)
        *(EXCLUDE_FILE(*crtend?.o *crtend.o) .ctors)
        *(SORT(.ctors.*))
        *(.ctors)

        *crtbegin.o(.dtors)
        *crtbegin?.o(.dtors)
        *(EXCLUDE_FILE(*crtend?.o *crtend.o) .dtors)
        *(SORT(.dtors.*))
        *(.dtors)

        *(.eh_frame*)
        . = ALIGN(4);
        __ram_text_end__ = .;
    } > RAM AT> FLASH
    __ram_text_source__ = LOADADDR(.text);
    . = ALIGN(4);

    .data : {
        __data_start__ = .;
        *(vtable)
        *(.time_critical*)

        . = ALIGN(4);
        *(.rodata*)
        . = ALIGN(4);

        *(.data*)

        . = ALIGN(4);
        *(.after_data.*)
        . = ALIGN(4);

        PROVIDE_HIDDEN (__mutex_array_start = .);
        KEEP(*(SORT(.mutex_array.*)))
        KEEP(*(.mutex_array))
        PROVIDE_HIDDEN (__mutex_array_end = .);

        . = ALIGN(4);
        PROVIDE_HIDDEN (__preinit_array_start = .);
        KEEP(*(SORT(.preinit_array.*)))
        KEEP(*(.preinit_array))
        PROVIDE_HIDDEN (__preinit_array_end = .);

        . = ALIGN(4);
        PROVIDE_HIDDEN (__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array))
        PROVIDE_HIDDEN (__init_array_end = .);

        . = ALIGN(4);
        PROVIDE_HIDDEN (__fini_array_start = .);
        *(SORT(.fini_array.*))
        *(.fini_array)
        PROVIDE_HIDDEN (__fini_array_end = .);

        *(.jcr)
        . = ALIGN(4);
        __data_end__ = .;
    } > RAM AT> FLASH
    __etext = LOADADDR(.data);

    .uninitialized_data (NOLOAD) : {
        . = ALIGN(4);
        __udata_end__ = .;
        *(.uninitialized_data*)
    } > RAM

    .scratch_x : {
        __scratch_x_start__ = .;
        *(.scratch_x.*)
        . = ALIGN(4);
        __scratch_x_end__ = .;
    } > SCRATCH_X AT > FLASH
    __scratch_x_source__ = LOADADDR(.scratch_x);

    .scratch_y : {
        __scratch_y_start__ = .;
        *(.scratch_y.*)
        . = ALIGN(4);
        __scratch_y_end__ = .;
    } > SCRATCH_Y AT > FLASH
    __scratch_y_source__ = LOADADDR(.scratch_y);

    .bss : {
        . = ALIGN(4);
        __bss_start__ = .;
        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.bss*)))
        *(COMMON)
        . = ALIGN(4);
        __bss_end__ = .;
    } > RAM

    .heap (NOLOAD) : {
        __end__ = .;
        end = __end__;
        KEEP(*(.heap*))
        __HeapLimit = .;
    } > RAM

    /* The configuration page, served to the computer as a disk when the device
       is put into configuration mode. */
    .section_disk : {
        hidswitchDiskImageStart = .;
        KEEP(*(.section_disk))
    } > DISK_IMAGE

    /* Version and checksum, filled in after linking by the packaging tool. */
    .section_metadata : {
        hidswitchFirmwareMetadataStart = .;
        KEEP(*(.section_metadata));
    } > FW_METADATA

    /* Pads the image out to exactly its nominal size, so that the binary a
       firmware transfer copies is always the same length and its checksum
       covers a known extent. */
    .fill : {
        FILL(0x00);
        . = ORIGIN(FW_METADATA) + LENGTH(FW_METADATA) - 1;
        BYTE(0x00)
    } > FW_METADATA

    /* Saved settings. Never loaded, only written at run time. */
    .section_settings (NOLOAD) : {
        hidswitchSettingsStart = .;
    } > SETTINGS

    .stack1_dummy (NOLOAD) : {
        *(.stack1*)
    } > SCRATCH_X

    .stack_dummy (NOLOAD) : {
        KEEP(*(.stack*))
    } > SCRATCH_Y

    .flash_end : {
        __flash_binary_end = .;
    } > FLASH

    /* Zero fill between the end of the executable and the disk image, so the
       gap has defined contents and the image checksum is reproducible. */
    .pad : {
        FILL(0x00)
        . = hidswitchDiskImageStart - __flash_binary_end - 1;
        BYTE(0x00)
        KEEP(*(.pad))
    } > FLASH

    __StackLimit = ORIGIN(RAM) + LENGTH(RAM);
    __StackOneTop = ORIGIN(SCRATCH_X) + LENGTH(SCRATCH_X);
    __StackTop = ORIGIN(SCRATCH_Y) + LENGTH(SCRATCH_Y);
    __StackOneBottom = __StackOneTop - SIZEOF(.stack1_dummy);
    __StackBottom = __StackTop - SIZEOF(.stack_dummy);
    PROVIDE(__stack = __StackTop);

    ASSERT(__StackLimit >= __HeapLimit, "region RAM overflowed")
    ASSERT(__binary_info_header_end - __logical_binary_start <= 256,
        "binary info must be in the first 256 bytes of the image")
}
