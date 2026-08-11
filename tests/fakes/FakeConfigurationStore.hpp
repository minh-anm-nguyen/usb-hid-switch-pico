#pragma once

// A configuration store that lives in memory, standing in for the flash sector
// the device really keeps its settings in.
//
// It is short because the interface it implements is short, which is the point
// of declaring that interface next to its consumer rather than as a general
// storage abstraction: the repository asked for three operations, so three
// operations are all a stand-in has to provide.

#include "hidswitch/core/config/ConfigurationRepository.hpp"
#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <vector>

namespace hidswitch::testing {

class FakeConfigurationStore final : public core::config::IConfigurationStore {
public:
    [[nodiscard]] bool read(util::Span<std::byte> destination) const override {
        ++readCount;

        if (!isReadable || contents.size() < destination.size()) {
            return false;
        }

        for (std::size_t index = 0; index < destination.size(); ++index) {
            destination[index] = contents[index];
        }

        return true;
    }

    [[nodiscard]] bool write(util::Span<const std::byte> source) override {
        ++writeCount;

        if (!isWritable) {
            return false;
        }

        contents.assign(source.begin(), source.end());
        isReadable = true;

        return true;
    }

    [[nodiscard]] bool erase() override {
        ++eraseCount;

        if (!isErasable) {
            return false;
        }

        contents.clear();
        isReadable = false;

        return true;
    }

    /// Corrupts one byte of what is stored, as a failing flash cell would.
    void flipByte(std::size_t offset) {
        if (offset < contents.size()) {
            contents[offset] ^= std::byte{0xFF};
        }
    }

    std::vector<std::byte> contents;

    bool isReadable = false;
    bool isWritable = true;
    bool isErasable = true;

    mutable int readCount = 0;
    int writeCount = 0;
    int eraseCount = 0;
};

}  // namespace hidswitch::testing
