#pragma once

// A firmware image store held in memory, standing in for the flash the device
// really keeps its image in.
//
// It can be made to fail a write, which is the interesting case: a transfer
// that completes over a flash cell that did not take the data must be caught by
// the checksum rather than left to boot.

#include "hidswitch/core/firmware/FirmwareUpdateCoordinator.hpp"
#include "hidswitch/core/protocol/Checksum.hpp"
#include "hidswitch/util/Span.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace hidswitch::testing {

class FakeFirmwareImageStore final : public core::firmware::IFirmwareImageStore {
public:
    explicit FakeFirmwareImageStore(std::uint32_t size) : image(size, std::byte{0xFF}) {}

    /// Fills the image with a recognisable pattern, as a real one would be.
    void fillWithPattern() {
        for (std::size_t index = 0; index < image.size(); ++index) {
            image[index] = static_cast<std::byte>((index * 31U + 7U) & 0xFFU);
        }
    }

    [[nodiscard]] std::uint32_t imageSize() const noexcept override {
        return static_cast<std::uint32_t>(image.size());
    }

    [[nodiscard]] std::uint32_t readWord(std::uint32_t address) const noexcept override {
        std::uint32_t value = 0;

        for (std::uint32_t index = 0; index < 4; ++index) {
            if (address + index < image.size()) {
                value |= static_cast<std::uint32_t>(image[address + index]) << (8U * index);
            }
        }

        return value;
    }

    [[nodiscard]] bool writePage(std::uint32_t address,
                                 util::Span<const std::byte> page) noexcept override {
        ++writtenPages;

        if (failWriteAtPage == writtenPages) {
            return false;
        }

        if (address + page.size() > image.size()) {
            return false;
        }

        for (std::size_t index = 0; index < page.size(); ++index) {
            // A cell that refuses to change is how a worn-out flash sector
            // behaves, and the checksum has to catch it.
            image[address + index] = corruptEveryWrite ? std::byte{0} : page[index];
        }

        return true;
    }

    [[nodiscard]] std::uint32_t checksumOfStoredImage() const noexcept override {
        return core::protocol::crc32(util::Span<const std::byte>(image.data(), image.size()));
    }

    [[nodiscard]] bool invalidate() noexcept override {
        ++invalidateCount;
        return true;
    }

    std::vector<std::byte> image;

    int writtenPages = 0;
    int invalidateCount = 0;

    /// Makes the nth page write fail outright.
    int failWriteAtPage = -1;

    /// Makes every write store zeroes instead of the data given.
    bool corruptEveryWrite = false;
};

}  // namespace hidswitch::testing
