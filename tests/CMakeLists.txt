# All core test suites compile into one executable. Building a separate binary
# per module would relink the framework and the core library dozens of times for
# no benefit; CTest still sees the suites individually because each one is
# registered with its own filter by hidswitch_add_test_suite().

add_executable(hidswitch_core_tests DoctestMain.cpp)

# Test-support headers (fakes, sample data) are included by path from the tests
# directory, so that a fake reads as `fakes/FakeX.hpp` wherever it is used.
target_include_directories(hidswitch_core_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(hidswitch_core_tests PRIVATE
    hidswitch::doctest
    hidswitch::core
    hidswitch::project_options
    hidswitch::project_warnings)

hidswitch_add_test_suite(NAME build.environment SOURCE BuildEnvironmentTest.cpp)
hidswitch_add_test_suite(NAME util.types SOURCE util/UtilTypesTest.cpp)
hidswitch_add_test_suite(NAME util.spsc-queue SOURCE util/SpscQueueTest.cpp)
hidswitch_add_test_suite(NAME protocol.checksum SOURCE core/protocol/ChecksumTest.cpp)
hidswitch_add_test_suite(NAME protocol.codec SOURCE core/protocol/PacketCodecTest.cpp)
hidswitch_add_test_suite(NAME protocol.framer SOURCE core/protocol/PacketFramerTest.cpp)
hidswitch_add_test_suite(NAME protocol.dispatcher SOURCE core/protocol/LinkMessageDispatcherTest.cpp)
hidswitch_add_test_suite(NAME hid.descriptor-parser SOURCE core/hid/ReportDescriptorParserTest.cpp)
hidswitch_add_test_suite(NAME hid.profile-builder SOURCE core/hid/InterfaceProfileBuilderTest.cpp)
hidswitch_add_test_suite(NAME hid.value-extractor SOURCE core/hid/ReportValueExtractorTest.cpp)
hidswitch_add_test_suite(NAME hid.keyboard-decoder SOURCE core/hid/KeyboardReportDecoderTest.cpp)
hidswitch_add_test_suite(NAME hid.pointer-decoder SOURCE core/hid/PointerReportDecoderTest.cpp)
hidswitch_add_test_suite(NAME input.keyboard-aggregator SOURCE core/input/KeyboardStateAggregatorTest.cpp)
hidswitch_add_test_suite(NAME input.hotkeys SOURCE core/input/HotkeyRegistryTest.cpp)
hidswitch_add_test_suite(NAME input.pointer SOURCE core/input/PointerMovementTest.cpp)
hidswitch_add_test_suite(NAME switching.arbiter SOURCE core/switching/ScreenSwitchArbiterTest.cpp)
hidswitch_add_test_suite(NAME switching.desktop-strategy SOURCE core/switching/DesktopSwitchStrategyTest.cpp)
hidswitch_add_test_suite(NAME config.repository SOURCE core/config/ConfigurationRepositoryTest.cpp)
hidswitch_add_test_suite(NAME config.field-registry SOURCE core/config/ConfigurationFieldRegistryTest.cpp)
hidswitch_add_test_suite(NAME scheduler.cooperative SOURCE core/scheduler/SchedulerTest.cpp)
hidswitch_add_test_suite(NAME scheduler.watchdog SOURCE core/scheduler/WatchdogSupervisorTest.cpp)
hidswitch_add_test_suite(NAME screensaver.controller SOURCE core/screensaver/ScreensaverControllerTest.cpp)
hidswitch_add_test_suite(NAME firmware.updater SOURCE core/firmware/FirmwareUpdateCoordinatorTest.cpp)
hidswitch_add_test_suite(NAME hal.abstraction SOURCE hal/HardwareAbstractionTest.cpp)
