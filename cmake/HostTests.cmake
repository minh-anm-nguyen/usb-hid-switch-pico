# Host-side unit test plumbing.
#
# Every core module compiles into one shared test executable, but each module's
# suite is registered with CTest separately. A failing run then names the module
# it came from, and `ctest -R <module>` reruns only that module without
# rebuilding or rerunning anything else.

include_guard(GLOBAL)

# Declares the vendored doctest header as an interface target. The include
# directory is marked SYSTEM so that the project's warning set — which doctest
# is not written against — does not fire on the framework's own headers.
function(hidswitch_define_test_framework)
    add_library(hidswitch_doctest INTERFACE)
    add_library(hidswitch::doctest ALIAS hidswitch_doctest)

    target_include_directories(hidswitch_doctest SYSTEM INTERFACE
        "${CMAKE_SOURCE_DIR}/external/doctest")

    # doctest's assertion macros compare values of mixed signedness on purpose;
    # the conversions happen inside the macro expansion, not in test code, so
    # the warnings carry no signal and would otherwise have to be suppressed at
    # every call site.
    target_compile_options(hidswitch_doctest INTERFACE
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-sign-conversion>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-conversion>)
endfunction()

# Adds one test suite to the shared executable and registers it with CTest.
#
#   hidswitch_add_test_suite(NAME protocol.codec SOURCE core/protocol/PacketCodecTest.cpp)
#
# NAME must match the TEST_SUITE(...) name used inside SOURCE, because it is
# passed to the runner as a filter. A mismatch would otherwise show up as a
# vacuously passing test, so the registration also fails the CTest entry when
# the filter selects no test cases at all.
function(hidswitch_add_test_suite)
    cmake_parse_arguments(PARSE_ARGV 0 ARG "" "NAME;SOURCE" "")

    if(NOT ARG_NAME)
        message(FATAL_ERROR "hidswitch_add_test_suite: NAME is required")
    endif()

    if(NOT ARG_SOURCE)
        message(FATAL_ERROR "hidswitch_add_test_suite(${ARG_NAME}): SOURCE is required")
    endif()

    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_SOURCE}")
        message(FATAL_ERROR "hidswitch_add_test_suite(${ARG_NAME}): no such file ${ARG_SOURCE}")
    endif()

    target_sources(hidswitch_core_tests PRIVATE "${ARG_SOURCE}")

    add_test(NAME "${ARG_NAME}"
        COMMAND hidswitch_core_tests "--test-suite=${ARG_NAME}" --no-skipped-summary)

    set_tests_properties("${ARG_NAME}" PROPERTIES
        FAIL_REGULAR_EXPRESSION "test cases: +0 "
        LABELS "core")
endfunction()
