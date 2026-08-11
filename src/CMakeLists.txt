# Layers are added innermost first, so that the dependency direction is visible
# in the order alone: utilities know nothing, the core knows the utilities, the
# platform knows the core, and the application knows everything.

add_subdirectory(util)
add_subdirectory(core)

# The platform layer exists only in the firmware build. In the host build there
# is no SDK to talk to, and its absence is what proves the core does not need
# one.
if(HIDSWITCH_BUILD_FIRMWARE)
    add_subdirectory(platform)
    add_subdirectory(usb)
    add_subdirectory(app)
endif()
