#include "hidswitch/core/input/KeyboardReport.hpp"

#include <cstring>

namespace hidswitch::core::input {

std::array<std::byte, KeyboardReport::kWireSize> KeyboardReport::toWireBytes() const noexcept {
    std::array<std::byte, kWireSize> bytes{};
    std::memcpy(bytes.data(), this, kWireSize);
    return bytes;
}

KeyboardReport KeyboardReport::fromWireBytes(util::Span<const std::byte> bytes) noexcept {
    KeyboardReport report;

    if (bytes.size() < kWireSize) {
        // A short payload is not a keyboard report. Returning an empty one
        // releases every key, which is the safe reading: a stuck key is worse
        // than a dropped one.
        return report;
    }

    std::memcpy(&report, bytes.data(), kWireSize);

    // The reserved byte is not trusted from the wire. Some keyboards put
    // vendor data there, and leaving it set would make two otherwise identical
    // reports compare unequal and defeat the change detection upstream.
    report.reserved_ = 0;

    return report;
}

}  // namespace hidswitch::core::input
