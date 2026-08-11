# The firmware image itself: the composition root and the entry point.
#
# This is the only target that names every layer at once, which is what a
# composition root is for. Nothing below it knows what it is being assembled
# with.

add_executable(hid_switch
    DeviceRuntime.cpp
    DeviceRuntimeHandlers.cpp
    FirmwareIdentity.cpp
    main.cpp)

target_link_libraries(hid_switch PRIVATE
    hidswitch::core
    hidswitch::platform
    hidswitch::usb
    hidswitch::vendor_facing_warnings)

hidswitch_apply_chip_definitions(hid_switch)

# Neither of the standard output streams goes anywhere on this device. Both are
# switched off explicitly, so that a stray print costs nothing rather than
# silently pulling the whole formatting machinery into the image.
pico_enable_stdio_usb(hid_switch 0)
pico_enable_stdio_uart(hid_switch 0)

hidswitch_configure_firmware_image(hid_switch)
