#pragma once

#include "hidswitch/util/Span.hpp"

#include <array>
#include <cstddef>
#include <type_traits>

namespace hidswitch::util {

/// A sequence with a fixed maximum length and no dynamic allocation.
///
/// Plenty of collections in this firmware have a known ceiling and a varying
/// occupancy: the six keycodes a boot report can carry, the keyboards found
/// behind one wireless dongle, the usages accumulated while walking a HID
/// descriptor. The C original expressed these as an array plus a separate
/// counter, which works right up until the two drift apart or a write runs past
/// the end. Keeping them together removes both failure modes.
///
/// Insertion past the capacity is reported rather than performed. A device that
/// sends more usages than the parser reserved room for is a device to degrade
/// gracefully with, not one to overflow a buffer for.
template <typename Element, std::size_t Capacity>
class StaticVector {
    static_assert(std::is_trivially_destructible_v<Element>,
                  "StaticVector default-constructs its whole storage and does not run destructors");

public:
    using value_type = Element;
    using size_type = std::size_t;
    using iterator = Element*;
    using const_iterator = const Element*;

    constexpr StaticVector() noexcept = default;

    [[nodiscard]] static constexpr size_type capacity() noexcept { return Capacity; }

    [[nodiscard]] constexpr size_type size() const noexcept { return size_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr bool isFull() const noexcept { return size_ == Capacity; }

    /// Appends an element. Returns false, changing nothing, when already full.
    constexpr bool pushBack(const Element& element) noexcept {
        if (isFull()) {
            return false;
        }

        storage_[size_++] = element;
        return true;
    }

    /// Removes the last element. Returns false, changing nothing, when empty.
    constexpr bool popBack() noexcept {
        if (empty()) {
            return false;
        }

        --size_;
        return true;
    }

    /// Drops every element. The storage itself is left as it is, since the
    /// element type is trivial and the size is what defines validity.
    constexpr void clear() noexcept { size_ = 0; }

    /// Unchecked access; `index` must be below size().
    [[nodiscard]] constexpr Element& operator[](size_type index) noexcept { return storage_[index]; }

    [[nodiscard]] constexpr const Element& operator[](size_type index) const noexcept {
        return storage_[index];
    }

    [[nodiscard]] constexpr Element& back() noexcept { return storage_[size_ - 1]; }

    [[nodiscard]] constexpr const Element& back() const noexcept { return storage_[size_ - 1]; }

    [[nodiscard]] constexpr iterator begin() noexcept { return storage_.data(); }

    [[nodiscard]] constexpr iterator end() noexcept { return storage_.data() + size_; }

    [[nodiscard]] constexpr const_iterator begin() const noexcept { return storage_.data(); }

    [[nodiscard]] constexpr const_iterator end() const noexcept { return storage_.data() + size_; }

    /// A view of the occupied portion, for passing the contents on without
    /// exposing the unused tail.
    [[nodiscard]] constexpr Span<Element> asSpan() noexcept {
        return Span<Element>(storage_.data(), size_);
    }

    [[nodiscard]] constexpr Span<const Element> asSpan() const noexcept {
        return Span<const Element>(storage_.data(), size_);
    }

    /// True when `element` is already present. Linear, which is the right
    /// choice at these capacities.
    [[nodiscard]] constexpr bool contains(const Element& element) const noexcept {
        for (size_type index = 0; index < size_; ++index) {
            if (storage_[index] == element) {
                return true;
            }
        }

        return false;
    }

private:
    std::array<Element, Capacity> storage_{};
    size_type size_ = 0;
};

}  // namespace hidswitch::util
