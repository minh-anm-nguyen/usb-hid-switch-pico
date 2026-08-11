#pragma once

#include "hidswitch/core/config/DeviceConfiguration.hpp"
#include "hidswitch/util/ByteAccess.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

namespace hidswitch::core::config {

/// Values the configuration protocol exposes that are not settings.
///
/// The protocol serves a configuration page running in a browser, and that page
/// wants to show the current state as well as edit the settings — which
/// computer is selected, where the pointer is, what firmware is running. These
/// are read-only by definition: they describe what the device is doing, and
/// writing to them would mean nothing.
struct RuntimeStatus {
    std::uint8_t activeOutput = 0;
    std::int16_t pointerX = 0;
    std::int16_t pointerY = 0;
    std::int16_t heldMouseButtons = 0;

    std::uint16_t firmwareVersion = 0;
    std::uint32_t firmwareChecksum = 0;

    std::uint8_t keyboardConnected = 0;
    std::uint8_t switchingLocked = 0;
    std::uint8_t relativePointerActive = 0;
};

/// What the configuration protocol is allowed to reach.
struct ConfigurationAccess {
    DeviceConfiguration& configuration;
    RuntimeStatus& status;
};

/// How a value should be presented by the configuration page.
///
/// The numbers are part of the protocol: the page reads them to decide how to
/// render and validate each field, so they are fixed.
enum class ValueType : std::uint8_t {
    UInt8  = 0,
    UInt16 = 1,
    UInt32 = 2,
    UInt64 = 3,
    Int8   = 4,
    Int16  = 5,
    Int32  = 6,
    Int64  = 7,
    Boolean = 8,
};

class ConfigurationField;

/// Copies a field's value into `destination`, returning how many bytes it took.
using FieldReadFunction = std::size_t (*)(const ConfigurationField& field,
                                          const ConfigurationAccess& access,
                                          util::Span<std::byte> destination);

/// Applies a new value from `source`. Returns false when the value does not fit.
using FieldWriteFunction = bool (*)(const ConfigurationField& field, ConfigurationAccess& access,
                                    util::Span<const std::byte> source);

/// One value reachable by index over the configuration protocol.
///
/// The original firmware described these as raw byte offsets into a global
/// structure. That works until a field is moved, at which point every offset
/// silently addresses the wrong thing — and nothing about an offset says what
/// type it points at, so a mistake writes four bytes over a one-byte field and
/// corrupts its neighbours. Here each entry names a member through a
/// pointer-to-member, so the compiler knows the type, computes the size, and
/// refuses an entry that names a member that does not exist.
class ConfigurationField {
public:
    constexpr ConfigurationField() noexcept = default;

    constexpr ConfigurationField(std::uint8_t index, ValueType type, std::uint8_t byteLength,
                                 bool isReadOnly, std::uint8_t outputIndex, std::string_view name,
                                 FieldReadFunction readFunction,
                                 FieldWriteFunction writeFunction) noexcept
        : index_(index),
          type_(type),
          byteLength_(byteLength),
          isReadOnly_(isReadOnly),
          outputIndex_(outputIndex),
          name_(name),
          read_(readFunction),
          write_(writeFunction) {}

    [[nodiscard]] constexpr std::uint8_t index() const noexcept { return index_; }

    [[nodiscard]] constexpr ValueType type() const noexcept { return type_; }

    /// Bytes the value occupies on the wire, which may be fewer than the type
    /// really needs — a payload has only seven bytes to spare after the index.
    [[nodiscard]] constexpr std::uint8_t byteLength() const noexcept { return byteLength_; }

    [[nodiscard]] constexpr bool isReadOnly() const noexcept { return isReadOnly_; }

    /// Which computer's settings block this field belongs to, for the fields
    /// that live in one.
    [[nodiscard]] constexpr std::uint8_t outputIndex() const noexcept { return outputIndex_; }

    [[nodiscard]] constexpr std::string_view name() const noexcept { return name_; }

    [[nodiscard]] constexpr bool isUsable() const noexcept { return read_ != nullptr; }

    /// Copies the value into `destination`. Returns how many bytes were written.
    [[nodiscard]] std::size_t read(const ConfigurationAccess& access,
                                   util::Span<std::byte> destination) const;

    /// Applies a value. Returns false for a read-only field or a short source.
    [[nodiscard]] bool write(ConfigurationAccess& access, util::Span<const std::byte> source) const;

private:
    std::uint8_t index_ = 0;
    ValueType type_ = ValueType::UInt8;
    std::uint8_t byteLength_ = 0;
    bool isReadOnly_ = true;
    std::uint8_t outputIndex_ = 0;
    std::string_view name_;
    FieldReadFunction read_ = nullptr;
    FieldWriteFunction write_ = nullptr;
};

/// Every value the configuration protocol exposes.
///
/// The indices are part of the protocol — the configuration page addresses
/// fields by number — so they are fixed and the gaps between the groups are
/// deliberate room to grow.
class ConfigurationFieldRegistry {
public:
    /// The field with the given protocol index, or nothing when there is none.
    [[nodiscard]] static std::optional<ConfigurationField> findByIndex(std::uint8_t index) noexcept;

    /// The field at `position` in the table, for walking the whole set. Used by
    /// the "read everything" request the configuration page opens with.
    [[nodiscard]] static std::optional<ConfigurationField> at(std::size_t position) noexcept;

    /// How many fields the table holds.
    [[nodiscard]] static std::size_t size() noexcept;
};

}  // namespace hidswitch::core::config
