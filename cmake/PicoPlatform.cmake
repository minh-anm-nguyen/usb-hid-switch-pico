# Locates, validates and initialises the Raspberry Pi Pico SDK.
#
# The two supported chips need different SDK generations and cannot share one
# tree: RP2350 silicon does not exist as far as SDK 1.x is concerned (it ships
# no src/rp2350 directory at all). The project therefore looks for a separate
# vendored SDK per chip and fails with an actionable message when the tree that
# matches the requested chip is missing or too old.
#
#   rp2040 -> SDK 1.5.0+, external/pico-sdk
#   rp2350 -> SDK 2.0.0+, external/pico-sdk-2
#
# Both defaults can be overridden with -DHIDSWITCH_PICO_SDK_PATH=<path>.

include_guard(GLOBAL)

# Reads PICO_SDK_VERSION_{MAJOR,MINOR,REVISION} out of an SDK tree without
# including any of its list files, so the version can be checked before the
# project commits to that SDK. Stores "major.minor.revision" in outVariable.
function(hidswitch_read_pico_sdk_version sdkPath outVariable)
    set(_versionFile "${sdkPath}/pico_sdk_version.cmake")

    if(NOT EXISTS "${_versionFile}")
        set(${outVariable} "0.0.0" PARENT_SCOPE)
        return()
    endif()

    file(READ "${_versionFile}" _contents)

    string(REGEX MATCH "set\\(PICO_SDK_VERSION_MAJOR[ \t]+([0-9]+)\\)" _ "${_contents}")
    set(_major "${CMAKE_MATCH_1}")
    string(REGEX MATCH "set\\(PICO_SDK_VERSION_MINOR[ \t]+([0-9]+)\\)" _ "${_contents}")
    set(_minor "${CMAKE_MATCH_1}")
    string(REGEX MATCH "set\\(PICO_SDK_VERSION_REVISION[ \t]+([0-9]+)\\)" _ "${_contents}")
    set(_revision "${CMAKE_MATCH_1}")

    if(_major STREQUAL "")
        set(${outVariable} "0.0.0" PARENT_SCOPE)
    else()
        set(${outVariable} "${_major}.${_minor}.${_revision}" PARENT_SCOPE)
    endif()
endfunction()

# Selects the SDK tree for HIDSWITCH_TARGET_CHIP, checks it is present and new
# enough, and pulls in the SDK's import machinery.
#
# Must run BEFORE project(), because the SDK installs the cross-compilation
# toolchain during the enable_language() step that project() performs. This is a
# macro rather than a function so the variables the SDK expects land in the
# caller's scope.
macro(hidswitch_prepare_pico_sdk)
    if(HIDSWITCH_TARGET_CHIP STREQUAL "rp2040")
        set(_hidswitchSdkDefault "${CMAKE_CURRENT_SOURCE_DIR}/external/pico-sdk")
        set(_hidswitchSdkMinimum "1.5.0")
        set(_hidswitchPicoBoard "pico")
        set(_hidswitchPicoPlatform "rp2040")
    elseif(HIDSWITCH_TARGET_CHIP STREQUAL "rp2350")
        set(_hidswitchSdkDefault "${CMAKE_CURRENT_SOURCE_DIR}/external/pico-sdk-2")
        set(_hidswitchSdkMinimum "2.0.0")
        set(_hidswitchPicoBoard "pico2")
        set(_hidswitchPicoPlatform "rp2350-arm-s")
    else()
        message(FATAL_ERROR
            "HIDSWITCH_TARGET_CHIP is '${HIDSWITCH_TARGET_CHIP}'; expected 'rp2040' or 'rp2350'.")
    endif()

    if(HIDSWITCH_PICO_SDK_PATH)
        set(_hidswitchSdkPath "${HIDSWITCH_PICO_SDK_PATH}")
    else()
        set(_hidswitchSdkPath "${_hidswitchSdkDefault}")
    endif()

    if(NOT EXISTS "${_hidswitchSdkPath}/pico_sdk_init.cmake")
        message(FATAL_ERROR
            "No Pico SDK for ${HIDSWITCH_TARGET_CHIP} at '${_hidswitchSdkPath}'.\n"
            "Vendor an SDK ${_hidswitchSdkMinimum} or newer there, or configure with "
            "-DHIDSWITCH_PICO_SDK_PATH=<path> to point at an existing tree.")
    endif()

    hidswitch_read_pico_sdk_version("${_hidswitchSdkPath}" _hidswitchSdkVersion)

    if(_hidswitchSdkVersion VERSION_LESS _hidswitchSdkMinimum)
        message(FATAL_ERROR
            "The SDK at '${_hidswitchSdkPath}' reports version ${_hidswitchSdkVersion}, but the "
            "${HIDSWITCH_TARGET_CHIP} target needs ${_hidswitchSdkMinimum} or newer.\n"
            "SDK 1.x predates RP2350 and carries no support for it whatsoever.")
    endif()

    message(STATUS "Pico SDK ${_hidswitchSdkVersion} for ${HIDSWITCH_TARGET_CHIP}: ${_hidswitchSdkPath}")

    set(PICO_SDK_PATH "${_hidswitchSdkPath}" CACHE PATH "Raspberry Pi Pico SDK location" FORCE)
    set(PICO_BOARD "${_hidswitchPicoBoard}" CACHE STRING "Pico SDK board definition" FORCE)
    set(PICO_PLATFORM "${_hidswitchPicoPlatform}" CACHE STRING "Pico SDK platform" FORCE)
    set(PICO_SDK_FETCH_FROM_GIT OFF CACHE BOOL "Never fetch the SDK over the network" FORCE)

    include("${_hidswitchSdkPath}/pico_sdk_init.cmake")
endmacro()

# Brings the SDK's targets into the build. Must run AFTER project(), since the
# SDK creates compiled targets that need the enabled languages.
macro(hidswitch_initialise_pico_sdk)
    pico_sdk_init()
endmacro()

# Compile definitions describing the target chip to C++ code, so that
# platform-dependent behaviour can be selected with `if constexpr` on a board
# traits type rather than with preprocessor branches spread across the sources.
function(hidswitch_apply_chip_definitions target)
    if(HIDSWITCH_TARGET_CHIP STREQUAL "rp2040")
        target_compile_definitions(${target} PUBLIC HIDSWITCH_CHIP_RP2040=1 HIDSWITCH_CHIP_RP2350=0)
    else()
        target_compile_definitions(${target} PUBLIC HIDSWITCH_CHIP_RP2040=0 HIDSWITCH_CHIP_RP2350=1)
    endif()
endfunction()
