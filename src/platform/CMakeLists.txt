# The platform layer: the only part of the firmware that includes an SDK header.
#
# Everything here implements an interface declared by the layer above it, so the
# dependency runs platform -> core and never the other way. That is what lets
# the core be compiled and tested by a plain hosted compiler while this half
# talks to the silicon.

add_library(hidswitch_platform STATIC
    rp2/PicoDevices.cpp
    rp2/PicoFlashStorage.cpp
    rp2/PicoSerialLink.cpp)

add_library(hidswitch::platform ALIAS hidswitch_platform)

target_include_directories(hidswitch_platform PUBLIC "${PROJECT_SOURCE_DIR}/include")

target_link_libraries(hidswitch_platform
    PUBLIC
        hidswitch::core
        pico_stdlib
        pico_multicore
        pico_unique_id
        hardware_flash
        hardware_uart
        hardware_gpio
        hardware_dma
        hardware_pio
        hardware_watchdog
    PRIVATE
        # The reduced warning set: everything except the complaints about
        # departures from standard C++, which the SDK's headers provoke and this
        # project cannot fix. This is the only layer that includes them.
        hidswitch::vendor_facing_warnings)

hidswitch_apply_chip_definitions(hidswitch_platform)
