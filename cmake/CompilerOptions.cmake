# Shared compile settings, exposed as two interface libraries that every real
# target links against:
#
#   hidswitch::project_options   language level and code-generation policy
#   hidswitch::project_warnings  the diagnostic set the code is expected to be clean under
#
# Keeping these separate lets vendored third-party code link the options while
# opting out of our (much stricter) warning set.

include_guard(GLOBAL)

# Creates the two interface libraries. Call once, from the top-level list file,
# after project() so that the compiler identification is already available.
function(hidswitch_define_compile_targets)
    add_library(hidswitch_project_options INTERFACE)
    add_library(hidswitch::project_options ALIAS hidswitch_project_options)

    target_compile_features(hidswitch_project_options INTERFACE cxx_std_17)

    # The firmware runs without an operating system, without a heap it may grow
    # into, and without anywhere to unwind an exception to. Turning both
    # mechanisms off also removes the unwind tables, which are pure size cost on
    # a part with 2 MB of flash shared between two firmware slots.
    if(HIDSWITCH_BUILD_FIRMWARE)
        target_compile_options(hidswitch_project_options INTERFACE
            $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
            $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
            $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>
            $<$<COMPILE_LANGUAGE:CXX>:-fno-use-cxa-atexit>)

        # Place every function and object in its own section so the linker can
        # drop whatever the composition root never references.
        target_compile_options(hidswitch_project_options INTERFACE
            -ffunction-sections
            -fdata-sections)
        target_link_options(hidswitch_project_options INTERFACE
            LINKER:--gc-sections
            LINKER:--print-memory-usage)
    endif()

    # Warnings that apply everywhere, including to code that includes SDK
    # headers.
    set(_portableWarnings
        -Wall
        -Wextra
        -Wshadow
        -Wnon-virtual-dtor
        -Wcast-align
        -Wunused
        -Woverloaded-virtual
        -Wconversion
        -Wsign-conversion
        -Wdouble-promotion
        -Wformat=2
        -Wimplicit-fallthrough)

    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        list(APPEND _portableWarnings
            -Wmisleading-indentation
            -Wduplicated-cond
            -Wduplicated-branches
            -Wlogical-op)
    endif()

    # Warnings the project's own code is clean under but the vendored headers
    # are not: the SDK uses statement expressions in its parameter-check macros
    # and named variadic macros, and the USB stack casts values to the type they
    # already have throughout its own inline helpers.
    #
    # Kept as a separate set rather than suppressed at the point of use, because
    # a suppression on a target loses to the interface library's own flag —
    # CMake emits the target's options first, and the last flag wins.
    set(_vendorIncompatibleWarnings
        -Wpedantic
        -Wvariadic-macros)

    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        list(APPEND _vendorIncompatibleWarnings -Wuseless-cast)
    endif()

    # Two sets, differing only in whether the vendor-incompatible warnings are
    # included. Everything in the project links the full set; only the layers
    # that include vendored headers link the reduced one.
    add_library(hidswitch_project_warnings INTERFACE)
    add_library(hidswitch::project_warnings ALIAS hidswitch_project_warnings)

    add_library(hidswitch_vendor_facing_warnings INTERFACE)
    add_library(hidswitch::vendor_facing_warnings ALIAS hidswitch_vendor_facing_warnings)

    # Applied only to C++, so that the C sources the SDK contributes to the same
    # build are compiled under its own expectations rather than this project's.
    foreach(_warning IN LISTS _portableWarnings)
        target_compile_options(hidswitch_project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:CXX>:${_warning}>)
        target_compile_options(hidswitch_vendor_facing_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:CXX>:${_warning}>)
    endforeach()

    foreach(_warning IN LISTS _vendorIncompatibleWarnings)
        target_compile_options(hidswitch_project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:CXX>:${_warning}>)
    endforeach()
endfunction()
