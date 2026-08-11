#include "hidswitch/core/protocol/RingBufferReader.hpp"

namespace hidswitch::core::protocol {

namespace {

/// Whether `value` is a power of two, and therefore whether subtracting one
/// yields a usable wrap mask.
[[nodiscard]] constexpr bool isPowerOfTwo(std::size_t value) noexcept {
    return value != 0 && (value & (value - 1)) == 0;
}

}  // namespace

RingBufferReader::RingBufferReader(util::Span<const std::byte> storage) noexcept {
    if (!isPowerOfTwo(storage.size())) {
        // Leave the reader unusable. Accepting the storage anyway would mean
        // wrapping with a mask that does not match the buffer, which corrupts
        // every packet quietly instead of failing where it can be seen.
        return;
    }

    storage_ = storage;
    mask_ = storage.size() - 1;
}

void RingBufferReader::consumeInto(util::Span<std::byte> destination) noexcept {
    for (std::size_t index = 0; index < destination.size(); ++index) {
        destination[index] = peek(index);
    }

    advance(destination.size());
}

}  // namespace hidswitch::core::protocol
