#include "hidswitch/core/config/ConfigurationFieldRegistry.hpp"

#include <array>

namespace hidswitch::core::config {

namespace {

/// Bytes a value may occupy on the wire.
///
/// A packet payload is eight bytes and the first carries the field index, so
/// seven remain. The two screensaver durations are the only values that would
/// like more; they are truncated to seven bytes, which still spans more than
/// two million years of microseconds.
constexpr std::uint8_t kMaximumValueBytes = 7;

/// The presentation type matching a C++ type, so the table does not have to
/// state it separately and cannot state it wrongly.
template <typename Value>
constexpr ValueType valueTypeOf() noexcept {
    if constexpr (std::is_same_v<Value, bool>) {
        return ValueType::Boolean;
    } else if constexpr (std::is_same_v<Value, std::uint8_t>) {
        return ValueType::UInt8;
    } else if constexpr (std::is_same_v<Value, std::uint16_t>) {
        return ValueType::UInt16;
    } else if constexpr (std::is_same_v<Value, std::uint32_t>) {
        return ValueType::UInt32;
    } else if constexpr (std::is_same_v<Value, std::uint64_t>) {
        return ValueType::UInt64;
    } else if constexpr (std::is_same_v<Value, std::int8_t>) {
        return ValueType::Int8;
    } else if constexpr (std::is_same_v<Value, std::int16_t>) {
        return ValueType::Int16;
    } else if constexpr (std::is_same_v<Value, std::int32_t>) {
        return ValueType::Int32;
    } else {
        return ValueType::Int64;
    }
}

/// How many bytes of a value travel on the wire.
template <typename Value>
constexpr std::uint8_t wireLengthOf() noexcept {
    return sizeof(Value) > kMaximumValueBytes ? kMaximumValueBytes
                                              : static_cast<std::uint8_t>(sizeof(Value));
}

/// Serialises the low `length` bytes of `value`, little-endian.
template <typename Value>
std::size_t writeValue(util::Span<std::byte> destination, Value value, std::size_t length) {
    if (destination.size() < length) {
        return 0;
    }

    const auto bits = static_cast<std::uint64_t>(value);

    for (std::size_t index = 0; index < length; ++index) {
        destination[index] = static_cast<std::byte>((bits >> (8U * index)) & 0xFFU);
    }

    return length;
}

/// Reads `length` little-endian bytes back into a value of the member's type.
template <typename Value>
bool readValue(util::Span<const std::byte> source, Value& destination, std::size_t length) {
    if (source.size() < length) {
        return false;
    }

    std::uint64_t bits = 0;

    for (std::size_t index = 0; index < length; ++index) {
        bits |= static_cast<std::uint64_t>(source[index]) << (8U * index);
    }

    destination = static_cast<Value>(bits);
    return true;
}

// The four shapes a field can have. Each is a template on the member it names,
// so the type comes from the declaration rather than from the table, and a
// table entry naming a member that does not exist fails to compile.

template <auto Member>
std::size_t readSetting(const ConfigurationField& field, const ConfigurationAccess& access,
                        util::Span<std::byte> destination) {
    return writeValue(destination, access.configuration.*Member, field.byteLength());
}

template <auto Member>
bool writeSetting(const ConfigurationField& field, ConfigurationAccess& access,
                  util::Span<const std::byte> source) {
    return readValue(source, access.configuration.*Member, field.byteLength());
}

template <auto Member>
std::size_t readOutput(const ConfigurationField& field, const ConfigurationAccess& access,
                       util::Span<std::byte> destination) {
    return writeValue(destination, access.configuration.outputs[field.outputIndex()].*Member,
                      field.byteLength());
}

template <auto Member>
bool writeOutput(const ConfigurationField& field, ConfigurationAccess& access,
                 util::Span<const std::byte> source) {
    return readValue(source, access.configuration.outputs[field.outputIndex()].*Member,
                     field.byteLength());
}

template <auto Outer, auto Inner>
std::size_t readOutputNested(const ConfigurationField& field, const ConfigurationAccess& access,
                             util::Span<std::byte> destination) {
    return writeValue(destination, (access.configuration.outputs[field.outputIndex()].*Outer).*Inner,
                      field.byteLength());
}

template <auto Outer, auto Inner>
bool writeOutputNested(const ConfigurationField& field, ConfigurationAccess& access,
                       util::Span<const std::byte> source) {
    return readValue(source, (access.configuration.outputs[field.outputIndex()].*Outer).*Inner,
                     field.byteLength());
}

template <auto Member>
std::size_t readStatus(const ConfigurationField& field, const ConfigurationAccess& access,
                       util::Span<std::byte> destination) {
    return writeValue(destination, access.status.*Member, field.byteLength());
}

/// The type a pointer-to-member points at.
template <typename Member>
struct MemberValue;

template <typename Owner, typename Value>
struct MemberValue<Value Owner::*> {
    using Type = Value;
};

template <auto Member>
using MemberValueType = typename MemberValue<decltype(Member)>::Type;

/// A writable setting shared by both computers.
template <auto Member>
constexpr ConfigurationField setting(std::uint8_t index, std::string_view name) {
    using Value = MemberValueType<Member>;

    return ConfigurationField{index,   valueTypeOf<Value>(), wireLengthOf<Value>(), false, 0, name,
                              &readSetting<Member>, &writeSetting<Member>};
}

/// A writable setting belonging to one computer.
template <auto Member>
constexpr ConfigurationField outputSetting(std::uint8_t index, std::uint8_t output,
                                           std::string_view name) {
    using Value = MemberValueType<Member>;

    return ConfigurationField{index,
                              valueTypeOf<Value>(),
                              wireLengthOf<Value>(),
                              false,
                              output,
                              name,
                              &readOutput<Member>,
                              &writeOutput<Member>};
}

/// A writable setting nested one level inside a computer's settings.
template <auto Outer, auto Inner>
constexpr ConfigurationField nestedOutputSetting(std::uint8_t index, std::uint8_t output,
                                                 std::string_view name) {
    using Value = MemberValueType<Inner>;

    return ConfigurationField{index,
                              valueTypeOf<Value>(),
                              wireLengthOf<Value>(),
                              false,
                              output,
                              name,
                              &readOutputNested<Outer, Inner>,
                              &writeOutputNested<Outer, Inner>};
}

/// A read-only value describing what the device is currently doing.
template <auto Member>
constexpr ConfigurationField statusValue(std::uint8_t index, std::string_view name) {
    using Value = MemberValueType<Member>;

    return ConfigurationField{index,   valueTypeOf<Value>(), wireLengthOf<Value>(), true, 0, name,
                              &readStatus<Member>, nullptr};
}

constexpr std::uint8_t kFirstOutput = 0;
constexpr std::uint8_t kSecondOutput = 1;

/// The whole set. Indices are part of the protocol and cannot be renumbered;
/// the gaps between groups are room to grow without disturbing them.
constexpr std::array kFields{
    // What the device is doing right now.
    statusValue<&RuntimeStatus::activeOutput>(0, "status.active-output"),
    statusValue<&RuntimeStatus::pointerX>(1, "status.pointer-x"),
    statusValue<&RuntimeStatus::pointerY>(2, "status.pointer-y"),
    statusValue<&RuntimeStatus::heldMouseButtons>(3, "status.mouse-buttons"),

    // The first computer.
    outputSetting<&OutputSettings::screenCount>(11, kFirstOutput, "output-a.screen-count"),
    outputSetting<&OutputSettings::horizontalSpeed>(12, kFirstOutput, "output-a.speed-x"),
    outputSetting<&OutputSettings::verticalSpeed>(13, kFirstOutput, "output-a.speed-y"),
    outputSetting<&OutputSettings::borderTop>(14, kFirstOutput, "output-a.border-top"),
    outputSetting<&OutputSettings::borderBottom>(15, kFirstOutput, "output-a.border-bottom"),
    outputSetting<&OutputSettings::operatingSystem>(16, kFirstOutput, "output-a.operating-system"),
    outputSetting<&OutputSettings::side>(17, kFirstOutput, "output-a.side"),
    outputSetting<&OutputSettings::parkPosition>(18, kFirstOutput, "output-a.park-position"),
    nestedOutputSetting<&OutputSettings::screensaver, &ScreensaverSettings::mode>(
        19, kFirstOutput, "output-a.screensaver-mode"),
    nestedOutputSetting<&OutputSettings::screensaver, &ScreensaverSettings::onlyWhenInactive>(
        20, kFirstOutput, "output-a.screensaver-only-when-inactive"),
    nestedOutputSetting<&OutputSettings::screensaver,
                        &ScreensaverSettings::idleBeforeStartMicroseconds>(
        21, kFirstOutput, "output-a.screensaver-idle-time"),
    nestedOutputSetting<&OutputSettings::screensaver,
                        &ScreensaverSettings::maximumRuntimeMicroseconds>(
        22, kFirstOutput, "output-a.screensaver-max-time"),

    // The second computer, at the same offsets thirty higher.
    outputSetting<&OutputSettings::screenCount>(41, kSecondOutput, "output-b.screen-count"),
    outputSetting<&OutputSettings::horizontalSpeed>(42, kSecondOutput, "output-b.speed-x"),
    outputSetting<&OutputSettings::verticalSpeed>(43, kSecondOutput, "output-b.speed-y"),
    outputSetting<&OutputSettings::borderTop>(44, kSecondOutput, "output-b.border-top"),
    outputSetting<&OutputSettings::borderBottom>(45, kSecondOutput, "output-b.border-bottom"),
    outputSetting<&OutputSettings::operatingSystem>(46, kSecondOutput, "output-b.operating-system"),
    outputSetting<&OutputSettings::side>(47, kSecondOutput, "output-b.side"),
    outputSetting<&OutputSettings::parkPosition>(48, kSecondOutput, "output-b.park-position"),
    nestedOutputSetting<&OutputSettings::screensaver, &ScreensaverSettings::mode>(
        49, kSecondOutput, "output-b.screensaver-mode"),
    nestedOutputSetting<&OutputSettings::screensaver, &ScreensaverSettings::onlyWhenInactive>(
        50, kSecondOutput, "output-b.screensaver-only-when-inactive"),
    nestedOutputSetting<&OutputSettings::screensaver,
                        &ScreensaverSettings::idleBeforeStartMicroseconds>(
        51, kSecondOutput, "output-b.screensaver-idle-time"),
    nestedOutputSetting<&OutputSettings::screensaver,
                        &ScreensaverSettings::maximumRuntimeMicroseconds>(
        52, kSecondOutput, "output-b.screensaver-max-time"),

    // Settings shared by both.
    setting<&DeviceConfiguration::forceMouseBootProtocol>(71, "force-mouse-boot-protocol"),
    setting<&DeviceConfiguration::forceKeyboardBootProtocol>(72, "force-keyboard-boot-protocol"),
    setting<&DeviceConfiguration::useCapsLockAsOutputIndicator>(73, "caps-lock-as-indicator"),
    setting<&DeviceConfiguration::switchHotkeyKeycode>(74, "switch-hotkey-keycode"),
    setting<&DeviceConfiguration::accelerationEnabled>(75, "acceleration-enabled"),
    setting<&DeviceConfiguration::enforceDevicePorts>(76, "enforce-device-ports"),
    setting<&DeviceConfiguration::edgeJumpThreshold>(77, "edge-jump-threshold"),

    // What is running, and what is connected.
    statusValue<&RuntimeStatus::firmwareVersion>(78, "firmware.version"),
    statusValue<&RuntimeStatus::firmwareChecksum>(79, "firmware.checksum"),
    statusValue<&RuntimeStatus::keyboardConnected>(80, "status.keyboard-connected"),
    statusValue<&RuntimeStatus::switchingLocked>(81, "status.switching-locked"),
    statusValue<&RuntimeStatus::relativePointerActive>(82, "status.relative-pointer"),
};

}  // namespace

std::size_t ConfigurationField::read(const ConfigurationAccess& access,
                                     util::Span<std::byte> destination) const {
    if (read_ == nullptr) {
        return 0;
    }

    return read_(*this, access, destination);
}

bool ConfigurationField::write(ConfigurationAccess& access,
                               util::Span<const std::byte> source) const {
    if (isReadOnly_ || write_ == nullptr) {
        return false;
    }

    return write_(*this, access, source);
}

std::optional<ConfigurationField> ConfigurationFieldRegistry::findByIndex(
    std::uint8_t index) noexcept {
    for (const ConfigurationField& field : kFields) {
        if (field.index() == index) {
            return field;
        }
    }

    return std::nullopt;
}

std::optional<ConfigurationField> ConfigurationFieldRegistry::at(std::size_t position) noexcept {
    if (position >= kFields.size()) {
        return std::nullopt;
    }

    return kFields[position];
}

std::size_t ConfigurationFieldRegistry::size() noexcept {
    return kFields.size();
}

}  // namespace hidswitch::core::config
