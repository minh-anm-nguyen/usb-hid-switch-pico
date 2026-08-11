#pragma once

#include "hidswitch/core/hid/HidInterfaceProfile.hpp"
#include "hidswitch/core/input/KeyboardReport.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <string_view>

namespace hidswitch::core::hid {

/// One way of reading a keyboard report.
///
/// Keyboards report keys in genuinely different ways, and which way a given
/// keyboard uses cannot always be known in advance. A boot-protocol report is a
/// fixed eight-byte layout. An N-key rollover keyboard sends a bitmap with one
/// bit per key. Everything else has to be read against the layout its own
/// descriptor declared. Each of these is a strategy, and a strategy that cannot
/// make sense of the bytes says so instead of guessing.
class IKeyboardReportDecoder {
public:
    IKeyboardReportDecoder() = default;
    IKeyboardReportDecoder(const IKeyboardReportDecoder&) = delete;
    IKeyboardReportDecoder& operator=(const IKeyboardReportDecoder&) = delete;

    virtual ~IKeyboardReportDecoder() = default;

    /// Attempts to read `reportBody` as a keyboard report.
    ///
    /// Returns false when the layout is not one this decoder can read — a
    /// signal to try the next strategy, not an error. `destination` is left
    /// cleared in that case, so a partial decode never reaches the host.
    [[nodiscard]] virtual bool tryDecode(util::Span<const std::byte> reportBody,
                                         const KeyboardProfile& keyboard,
                                         input::KeyboardReport& destination) const noexcept = 0;

    /// A short name, for diagnostics and for the tests that assert which
    /// strategy handled a given device.
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

protected:
    IKeyboardReportDecoder(IKeyboardReportDecoder&&) = default;
    IKeyboardReportDecoder& operator=(IKeyboardReportDecoder&&) = default;
};

/// Reads the fixed layout every keyboard supports when asked to speak the boot
/// protocol: a modifier byte, a reserved byte, and six keycode slots.
class BootProtocolKeyboardDecoder final : public IKeyboardReportDecoder {
public:
    [[nodiscard]] bool tryDecode(util::Span<const std::byte> reportBody,
                                 const KeyboardProfile& keyboard,
                                 input::KeyboardReport& destination) const noexcept override;

    [[nodiscard]] std::string_view name() const noexcept override { return "boot-protocol"; }
};

/// Reads a bitmap with one bit per key, which is how a keyboard reports an
/// arbitrary number of keys held at once.
///
/// Refuses the report when the descriptor's own numbers do not add up — when
/// the usage range does not match the bitmap width, or the modifier field is
/// not the expected byte. Several wireless dongles declare an N-key rollover
/// collection and then transmit ordinary boot-style reports, and decoding those
/// against a matrix layout produces convincing nonsense.
class KeyMatrixKeyboardDecoder final : public IKeyboardReportDecoder {
public:
    [[nodiscard]] bool tryDecode(util::Span<const std::byte> reportBody,
                                 const KeyboardProfile& keyboard,
                                 input::KeyboardReport& destination) const noexcept override;

    [[nodiscard]] std::string_view name() const noexcept override { return "key-matrix"; }
};

/// Reads the report against the layout the device's own descriptor declared:
/// the modifier field wherever it was placed, and keycodes from whichever byte
/// offsets were named as array slots.
class DescribedLayoutKeyboardDecoder final : public IKeyboardReportDecoder {
public:
    [[nodiscard]] bool tryDecode(util::Span<const std::byte> reportBody,
                                 const KeyboardProfile& keyboard,
                                 input::KeyboardReport& destination) const noexcept override;

    [[nodiscard]] std::string_view name() const noexcept override { return "described-layout"; }
};

/// Chooses a strategy for an arriving report and falls back when one refuses.
///
/// The order matters and is not arbitrary:
///
///   1. If the interface was switched to the boot protocol, the layout is fixed
///      by the specification and nothing else needs consulting.
///   2. A keyboard whose descriptor declared a key matrix gets the matrix
///      decoder — but only if it accepts the report, since a fair number of
///      devices declare one and do not use it.
///   3. A report of exactly the boot-protocol length from an interface with no
///      report IDs is almost certainly a boot-protocol report, whatever the
///      descriptor said.
///   4. Otherwise, the layout the descriptor described.
///
/// Falling back rather than failing is what keeps unusual keyboards working. A
/// keyboard decoded by a slightly wrong strategy may drop a key; a keyboard
/// that fails to decode at all appears broken.
class KeyboardReportRouter {
public:
    /// Which strategy read a report, or that none could.
    enum class Strategy : std::uint8_t {
        None,
        BootProtocol,
        KeyMatrix,
        DescribedLayout,
    };

    struct Outcome {
        bool decoded = false;
        Strategy strategy = Strategy::None;
    };

    KeyboardReportRouter() = default;

    /// Reads `rawReport` — including its report ID byte, if the interface uses
    /// them — into `destination`.
    ///
    /// `interfaceUsesBootProtocol` reflects what the interface was actually
    /// switched to, which the USB host layer knows and the descriptor does not.
    [[nodiscard]] Outcome decode(util::Span<const std::byte> rawReport,
                                 const HidInterfaceProfile& profile,
                                 bool interfaceUsesBootProtocol,
                                 input::KeyboardReport& destination) const noexcept;

private:
    BootProtocolKeyboardDecoder bootProtocolDecoder_;
    KeyMatrixKeyboardDecoder keyMatrixDecoder_;
    DescribedLayoutKeyboardDecoder describedLayoutDecoder_;
};

}  // namespace hidswitch::core::hid
