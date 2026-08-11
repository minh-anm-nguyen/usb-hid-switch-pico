# The hardware-independent core.
#
# This library must stay compilable by a plain hosted C++17 compiler. Nothing in
# it may include a Pico SDK or TinyUSB header - that is what makes the whole of
# it reachable from the unit tests, and what keeps the decisions about switching,
# parsing and configuration separable from the parts that drive the silicon.
# Hardware is reached only through the interfaces in hidswitch/hal.

add_library(hidswitch_core STATIC
    config/ConfigurationFieldRegistry.cpp
    config/ConfigurationRepository.cpp
    config/DeviceConfiguration.cpp
    firmware/FirmwareUpdateCoordinator.cpp
    hid/HidInterfaceProfile.cpp
    hid/InterfaceProfileBuilder.cpp
    hid/KeyboardReportDecoder.cpp
    hid/PointerReportDecoder.cpp
    hid/ReportDescriptorParser.cpp
    hid/ReportValueExtractor.cpp
    input/HotkeyRegistry.cpp
    input/KeyboardReport.cpp
    input/KeyboardStateAggregator.cpp
    input/MouseMovementScaler.cpp
    input/MouseReport.cpp
    protocol/Checksum.cpp
    protocol/LinkMessageDispatcher.cpp
    protocol/LinkMessageType.cpp
    protocol/MessageAdmissionPolicy.cpp
    protocol/LinkPacket.cpp
    protocol/PacketCodec.cpp
    protocol/PacketFramer.cpp
    protocol/RingBufferReader.cpp
    screensaver/ScreensaverController.cpp
    screensaver/ScreensaverPattern.cpp
    switching/DesktopSwitchStrategy.cpp
    switching/ScreenLayout.cpp
    switching/ScreenSwitchArbiter.cpp)

add_library(hidswitch::core ALIAS hidswitch_core)

target_include_directories(hidswitch_core PUBLIC "${PROJECT_SOURCE_DIR}/include")

target_link_libraries(hidswitch_core
    PUBLIC hidswitch::util
    PRIVATE hidswitch::project_warnings)
