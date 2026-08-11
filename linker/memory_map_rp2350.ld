/* Flash and memory layout for the RP2350 build.
 *
 * The same four regions as the RP2040 map, over a part with more of everything.
 * Three things differ, and all three come from the silicon rather than from
 * this project:
 *
 *   - The boot ROM enters the image at a point named in an embedded block
 *     rather than through a fixed second-stage loader, so that block has to be
 *     kept and the loader is optional.
 *   - There is 512 kB of main memory instead of 256, and the two scratch banks
 *     sit above it rather than immediately after.
 *   - The board this targets carries 4 MB of flash rather than 2, which only
 *     moves where the settings live.
 *
 * The firmware image itself is deliberately the same size on both parts. A
 * transfer between two boards copies a fixed number of bytes, and the two ends
 * have to agree on how many.
 */

__EXECUTABLE_LEN = 188k;
__DISK_IMAGE_LEN = 64k;
__METADATA_LEN = 4k;
__TOTAL_IMAGE_LEN = 256k;

__FLASH_TOTAL_LEN = 4096k;
__SETTINGS_LEN = 4k;

MEMORY
{
    FLASH(rx) : ORIGIN = 0x10000000, LENGTH = __EXECUTABLE_LEN
    DISK_IMAGE(rw) : ORIGIN = 0x10000000 + __EXECUTABLE_LEN, LENGTH = __DISK_IMAGE_LEN
    FW_METADATA(rw) : ORIGIN = 0x10000000 + (__TOTAL_IMAGE_LEN - __METADATA_LEN), LENGTH = __METADATA_LEN

    SETTINGS(rw) : ORIGIN = 0x10000000 + (__FLASH_TOTAL_LEN - __SETTINGS_LEN), LENGTH = __SETTINGS_LEN

    RAM(rwx) : ORIGIN = 0x20000000, LENGTH = 512k
    SCRATCH_X(rwx) : ORIGIN = 0x20080000, LENGTH = 4k
    SCRATCH_Y(rwx) : ORIGIN = 0x20081000, LENGTH = 4k
}

PROVIDE(hidswitchFirmwareMetadata = ORIGIN(FW_METADATA));

ENTRY(_entry_point)

SECTIONS
{
    .flash_begin : {
        hidswitchFirmwareImageStart = .;
        __flash_binary_start = .;
    } > FLASH

    /* The boot ROM finds its entry point through the embedded block, which is
       why that must survive even though nothing in the program refers to it. */
    .flashtext : {
        __logical_binary_start = .;
        KEEP (*(.vectors))
        KEEP (*(.binary_info_header))
        __binary_info_header_end = .;
        KEEP (*(.embedded_block))
        __embedded_block_end = .;
        KEEP (*(.reset))
        . = ALIGN(4);
    } > FLASH

    /* Optional here, unlike on the earlier part: the boot ROM sets up execution
       from flash itself and only calls this if the image provides it. */
    .boot2 : {
        __boot2_start__ = .;
        *(.boot2)
        __boot2_end__ = .;
    } > FLASH

    ASSERT(__boot2_end__ - __boot2_start__ <= 256,
        "ERROR: the flash setup routine must fit in 256 bytes")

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

    .section_disk : {
        hidswitchDiskImageStart = .;
        KEEP(*(.section_disk))
    } > DISK_IMAGE

    .section_metadata : {
        hidswitchFirmwareMetadataStart = .;
        KEEP(*(.section_metadata));
    } > FW_METADATA

    .fill : {
        FILL(0x00);
        . = ORIGIN(FW_METADATA) + LENGTH(FW_METADATA) - 1;
        BYTE(0x00)
    } > FW_METADATA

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
        PROVIDE(__flash_binary_end = .);
    } > FLASH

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

    /* Both limits are wider than on the earlier part, whose vector table is
       much shorter and whose boot ROM looks in a narrower window. */
    ASSERT(__binary_info_header_end - __logical_binary_start <= 1024,
        "binary info must be in the first 1024 bytes of the image")
    ASSERT(__embedded_block_end - __logical_binary_start <= 4096,
        "the embedded block must be in the first 4096 bytes of the image")
}
