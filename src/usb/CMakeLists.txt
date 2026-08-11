# The USB layer: descriptors, the device side the computer sees, and the host
# side a keyboard or mouse plugs into.
#
# Kept apart from the platform layer because it is not really about the chip.
# The device presents the same interfaces and reports whichever part it runs on;
# what varies is only where the pins are.

# The software USB host, implemented on the programmable IO blocks. Built here
# rather than taken as a prebuilt library because it needs its PIO programs
# assembled against the SDK the rest of the build is using.
add_library(hidswitch_pio_usb STATIC
    "${HIDSWITCH_PIO_USB_DIR}/src/pio_usb.c"
    "${HIDSWITCH_PIO_USB_DIR}/src/pio_usb_host.c"
    "${HIDSWITCH_PIO_USB_DIR}/src/usb_crc.c")

pico_generate_pio_header(hidswitch_pio_usb "${HIDSWITCH_PIO_USB_DIR}/src/usb_tx.pio")
pico_generate_pio_header(hidswitch_pio_usb "${HIDSWITCH_PIO_USB_DIR}/src/usb_rx.pio")

target_include_directories(hidswitch_pio_usb PUBLIC
    "${HIDSWITCH_PIO_USB_DIR}/src"
    "${PROJECT_SOURCE_DIR}/include/hidswitch/usb")

target_link_libraries(hidswitch_pio_usb PUBLIC
    pico_stdlib
    pico_multicore
    hardware_pio
    hardware_dma)

# The stack is told to let the USB library manage the PIO port itself, and where
# the data pins are. Both are compile-time facts for the library, not settings.
target_compile_definitions(hidswitch_pio_usb PUBLIC
    PIO_USB_USE_TINYUSB=1
    PIO_USB_DP_PIN_DEFAULT=14)

# The configuration page, turned into a small FAT volume the device can present.
# Built here rather than committed, so the page is edited as a page and the two
# can never disagree.
set(HIDSWITCH_DISK_IMAGE "${CMAKE_CURRENT_BINARY_DIR}/config-disk.img")

add_custom_command(
    OUTPUT "${HIDSWITCH_DISK_IMAGE}"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/make_config_disk.py"
            "${PROJECT_SOURCE_DIR}/webconfig/config.html" "${HIDSWITCH_DISK_IMAGE}"
    DEPENDS "${PROJECT_SOURCE_DIR}/tools/make_config_disk.py"
            "${PROJECT_SOURCE_DIR}/webconfig/config.html"
    COMMENT "Building the configuration disk image"
    VERBATIM)

set_property(SOURCE ConfigurationDisk.S APPEND PROPERTY OBJECT_DEPENDS "${HIDSWITCH_DISK_IMAGE}")
set_property(SOURCE ConfigurationDisk.S APPEND PROPERTY COMPILE_OPTIONS "-x" "assembler-with-cpp")
set_property(SOURCE ConfigurationDisk.S APPEND PROPERTY COMPILE_DEFINITIONS
    "HIDSWITCH_DISK_IMAGE_PATH=\"${HIDSWITCH_DISK_IMAGE}\"")

add_library(hidswitch_usb STATIC
    ComputerInterface.cpp
    ConfigurationDisk.cpp
    ConfigurationDisk.S
    InputDeviceHost.cpp
    UsbDescriptors.cpp
    "${PICO_TINYUSB_PATH}/src/portable/raspberrypi/pio_usb/dcd_pio_usb.c"
    "${PICO_TINYUSB_PATH}/src/portable/raspberrypi/pio_usb/hcd_pio_usb.c")

add_library(hidswitch::usb ALIAS hidswitch_usb)

target_include_directories(hidswitch_usb PUBLIC
    "${PROJECT_SOURCE_DIR}/include"
    # The stack looks for its configuration by the bare name tusb_config.h, so
    # the directory holding it goes on the path rather than the file being
    # included by its own path from somewhere.
    "${PROJECT_SOURCE_DIR}/include/hidswitch/usb")

target_link_libraries(hidswitch_usb
    PUBLIC
        hidswitch::core
        hidswitch::platform
        hidswitch_pio_usb
        tinyusb_device
        tinyusb_host
        pico_unique_id
    PRIVATE
        hidswitch::vendor_facing_warnings)

hidswitch_apply_chip_definitions(hidswitch_usb)
