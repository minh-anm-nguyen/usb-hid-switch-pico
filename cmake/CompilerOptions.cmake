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

    add_library(hidswitch_project_warnings INTERFACE)
    add_library(hidswitch::project_warnings ALIAS hidswitch_project_warnings)

    set(_warnings
        -Wall
        -Wextra
        -Wshadow
        -Wnon-virtual-dtor
        -Wcast-align
        -Wunused
        -Woverloaded-virtual
        -Wpedantic
        -Wconversion
        -Wsign-conversion
        -Wdouble-promotion
        -Wformat=2
        -Wimplicit-fallthrough)

    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        list(APPEND _warnings
            -Wmisleading-indentation
            -Wduplicated-cond
            -Wduplicated-branches
            -Wlogical-op
            -Wuseless-cast)
    endif()

    # -Wuseless-cast and the C++-only warnings must not reach the C sources that
    # the Pico SDK contributes to the same build.
    foreach(_warning IN LISTS _warnings)
        target_compile_options(hidswitch_project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:CXX>:${_warning}>)
    endforeach()
endfunction()
