cmake_minimum_required(VERSION 3.20)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

# ---------------------------------------------------------------------------
#  Firmware version
#
#  The version is written into the image metadata section. Two boards linked by
#  the serial cable exchange it in their heartbeat, which is how the board
#  running the older build knows to pull the newer one across the wire.
# ---------------------------------------------------------------------------
set(HIDSWITCH_VERSION_MAJOR 1 CACHE STRING "Firmware major version")
set(HIDSWITCH_VERSION_MINOR 0 CACHE STRING "Firmware minor version")

# ---------------------------------------------------------------------------
#  Build configuration
#
#  The tree builds in one of two mutually exclusive shapes:
#
#    firmware    cross-compiled for RP2040 or RP2350, links the Pico SDK
#    host tests  compiled natively, covers src/core only
#
#  The split is what keeps the core logic honest: anything that reaches for the
#  SDK or for TinyUSB stops compiling in the host configuration, so the
#  hardware-independent layer cannot quietly acquire a hardware dependency.
# ---------------------------------------------------------------------------
option(HIDSWITCH_BUILD_FIRMWARE "Build the microcontroller firmware image" ON)
option(HIDSWITCH_BUILD_TESTS "Build the host-side unit test suite" OFF)

set(HIDSWITCH_TARGET_CHIP "rp2040" CACHE STRING "Target microcontroller (rp2040 or rp2350)")
set_property(CACHE HIDSWITCH_TARGET_CHIP PROPERTY STRINGS rp2040 rp2350)

set(HIDSWITCH_PICO_SDK_PATH "" CACHE PATH "Override the vendored Pico SDK location")

set(HIDSWITCH_PIO_USB_DIR "${CMAKE_CURRENT_LIST_DIR}/external/Pico-PIO-USB"
    CACHE PATH "Location of the PIO USB host implementation")

if(HIDSWITCH_BUILD_FIRMWARE AND HIDSWITCH_BUILD_TESTS)
    message(FATAL_ERROR
        "HIDSWITCH_BUILD_FIRMWARE and HIDSWITCH_BUILD_TESTS are mutually exclusive: the firmware "
        "is cross-compiled while the tests run natively. Configure two build trees instead — see "
        "the 'rp2040' and 'host-tests' presets.")
endif()

if(NOT HIDSWITCH_BUILD_FIRMWARE AND NOT HIDSWITCH_BUILD_TESTS)
    message(FATAL_ERROR "Nothing to build: enable HIDSWITCH_BUILD_FIRMWARE or HIDSWITCH_BUILD_TESTS.")
endif()

# The SDK installs the cross toolchain, so it has to be in place before
# project() enables the languages.
if(HIDSWITCH_BUILD_FIRMWARE)
    include(PicoPlatform)
    hidswitch_prepare_pico_sdk()
endif()

project(hid_switch
    VERSION ${HIDSWITCH_VERSION_MAJOR}.${HIDSWITCH_VERSION_MINOR}.0
    DESCRIPTION "Dual-board USB keyboard and mouse switch for RP2 microcontrollers"
    HOMEPAGE_URL "https://github.com/minh-anm-nguyen/usb-hid-switch-pico"
    LANGUAGES C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(CompilerOptions)
hidswitch_define_compile_targets()

if(HIDSWITCH_BUILD_FIRMWARE)
    hidswitch_initialise_pico_sdk()

    # Asked for here as well as by the SDK, because the SDK's answer is scoped
    # to where it asked and does not reach this project's own build steps.
    # Python builds the configuration disk image and stamps the finished image
    # with its version and checksum.
    find_package(Python3 COMPONENTS Interpreter REQUIRED)

    include(FirmwareImage)
endif()

add_subdirectory(src)

if(HIDSWITCH_BUILD_TESTS)
    include(HostTests)
    hidswitch_define_test_framework()

    enable_testing()
    add_subdirectory(tests)
endif()

if(HIDSWITCH_BUILD_FIRMWARE)
    set(_configurationSummary "firmware for ${HIDSWITCH_TARGET_CHIP}")
else()
    set(_configurationSummary "host tests")
endif()

message(STATUS "hid_switch ${PROJECT_VERSION} — ${_configurationSummary}, ${CMAKE_BUILD_TYPE}")
