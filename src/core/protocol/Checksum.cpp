#include "hidswitch/core/protocol/Checksum.hpp"

namespace hidswitch::core::protocol {

void Crc32::update(util::Span<const std::byte> data) noexcept {
    for (const std::byte value : data) {
        update(value);
    }
}

std::uint32_t crc32(util::Span<const std::byte> data) noexcept {
    Crc32 checksum;
    checksum.update(data);
    return checksum.digest();
}

}  // namespace hidswitch::core::protocol
