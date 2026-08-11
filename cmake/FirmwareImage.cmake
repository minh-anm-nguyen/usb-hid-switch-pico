# Turns a linked executable into a firmware image the device can run.
#
# Two things have to happen that an ordinary link does not do. The program has
# to be laid out by this project's own memory map rather than the SDK's, because
# the flash holds regions the SDK knows nothing about — the configuration page,
# the image metadata, the saved settings. And the image has to be padded to a
# fixed length, because a firmware transfer between the two boards copies a
# known number of bytes and checksums exactly that extent.

include_guard(GLOBAL)

# Applies the memory map for the target chip and produces the loadable outputs.
function(hidswitch_configure_firmware_image target)
    set(_linkerScript "${PROJECT_SOURCE_DIR}/linker/memory_map_${HIDSWITCH_TARGET_CHIP}.ld")

    if(NOT EXISTS "${_linkerScript}")
        message(FATAL_ERROR
            "No memory map for ${HIDSWITCH_TARGET_CHIP}: expected ${_linkerScript}")
    endif()

    # The whole program is copied into RAM at start-up and runs from there.
    # Not an optimisation: the firmware rewrites its own flash while running,
    # and code executing from flash cannot survive that. Declared before the
    # memory map is applied, because it is what makes the start-up code perform
    # the copy the map's layout assumes.
    pico_set_binary_type(${target} copy_to_ram)

    pico_set_linker_script(${target} "${_linkerScript}")

    # The version the two boards compare in their heartbeats. Encoded as major
    # times a thousand plus minor, so ordinary comparison orders releases.
    math(EXPR _firmwareVersion "${HIDSWITCH_VERSION_MAJOR} * 1000 + ${HIDSWITCH_VERSION_MINOR}")

    target_compile_definitions(${target} PRIVATE
        HIDSWITCH_FIRMWARE_VERSION=${_firmwareVersion})

    # A .uf2 alongside the .elf, which is how firmware is normally installed:
    # the device appears as a disk and the file is copied onto it.
    pico_add_extra_outputs(${target})

    # Reported after every link, because the image has a hard ceiling — the
    # memory map gives the executable 188 kB and the regions after it cannot
    # move — and finding that out at link time is far better than finding it out
    # when a transfer overwrites something.
    target_link_options(${target} PRIVATE LINKER:--print-memory-usage)
endfunction()
