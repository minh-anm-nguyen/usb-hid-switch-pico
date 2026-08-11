#pragma once

#include <array>
#include <cstddef>
#include <type_traits>

namespace hidswitch::util {

/// A non-owning view over a contiguous sequence of objects.
///
/// C++17 predates std::span, yet buffers are passed across nearly every
/// boundary in this firmware: DMA rings into the packet framer, HID reports
/// into the decoders, flash pages into the storage layer. Handing those around
/// as a bare pointer loses the length exactly where it matters most, and
/// handing them around as a container would force a copy. This is the subset of
/// the C++20 interface the codebase actually uses.
///
/// A Span never owns what it points at and never outlives it; it is meant to be
/// taken by value as a parameter, not stored.
template <typename Element>
class Span {
public:
    using element_type    = Element;
    using value_type      = std::remove_cv_t<Element>;
    using size_type       = std::size_t;
    using pointer         = Element*;
    using reference       = Element&;
    using iterator        = Element*;
    using const_iterator  = const Element*;

    /// Marks "as many elements as remain" in subspan().
    static constexpr size_type kDynamicExtent = static_cast<size_type>(-1);

    constexpr Span() noexcept = default;

    /// Views `count` elements starting at `first`.
    constexpr Span(pointer first, size_type count) noexcept : data_(first), size_(count) {}

    /// Views the half-open range [first, last).
    constexpr Span(pointer first, pointer last) noexcept
        : data_(first), size_(static_cast<size_type>(last - first)) {}

    /// Views a C array whole, deducing its length.
    template <std::size_t Extent>
    constexpr Span(Element (&array)[Extent]) noexcept : data_(array), size_(Extent) {}

    /// Views a mutable std::array whole.
    template <std::size_t Extent>
    constexpr Span(std::array<value_type, Extent>& array) noexcept
        : data_(array.data()), size_(Extent) {}

    /// Views a const std::array whole. Only available when the element type is
    /// itself const, so that constness cannot be cast away by accident.
    template <std::size_t Extent, typename Qualified = Element,
              typename = std::enable_if_t<std::is_const_v<Qualified>>>
    constexpr Span(const std::array<value_type, Extent>& array) noexcept
        : data_(array.data()), size_(Extent) {}

    /// Converts Span<T> to Span<const T>. The qualification-conversion check on
    /// array-of-pointer types is what rejects unrelated element types while
    /// still allowing the const-adding direction.
    template <typename Other,
              typename = std::enable_if_t<std::is_convertible_v<Other (*)[], Element (*)[]>>>
    constexpr Span(const Span<Other>& other) noexcept : data_(other.data()), size_(other.size()) {}

    [[nodiscard]] constexpr pointer data() const noexcept { return data_; }

    [[nodiscard]] constexpr size_type size() const noexcept { return size_; }

    /// Size of the viewed range in bytes rather than in elements.
    [[nodiscard]] constexpr size_type sizeBytes() const noexcept { return size_ * sizeof(Element); }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    /// Unchecked element access; the caller is responsible for the bound.
    [[nodiscard]] constexpr reference operator[](size_type index) const noexcept {
        return data_[index];
    }

    [[nodiscard]] constexpr reference front() const noexcept { return data_[0]; }

    [[nodiscard]] constexpr reference back() const noexcept { return data_[size_ - 1]; }

    [[nodiscard]] constexpr iterator begin() const noexcept { return data_; }

    [[nodiscard]] constexpr iterator end() const noexcept { return data_ + size_; }

    /// The first `count` elements, clamped to the size of this span.
    [[nodiscard]] constexpr Span first(size_type count) const noexcept {
        return Span(data_, count < size_ ? count : size_);
    }

    /// The last `count` elements, clamped to the size of this span.
    [[nodiscard]] constexpr Span last(size_type count) const noexcept {
        const size_type taken = count < size_ ? count : size_;
        return Span(data_ + (size_ - taken), taken);
    }

    /// A view of `count` elements starting at `offset`. An offset past the end
    /// yields an empty span rather than undefined behaviour, so that callers
    /// walking a buffer can stop on empty() instead of bounds-checking first.
    [[nodiscard]] constexpr Span subspan(size_type offset,
                                         size_type count = kDynamicExtent) const noexcept {
        if (offset >= size_) {
            return Span();
        }

        const size_type remaining = size_ - offset;
        return Span(data_ + offset, count < remaining ? count : remaining);
    }

private:
    pointer data_ = nullptr;
    size_type size_ = 0;
};

// Deduction guides, so that Span(buffer) and Span(pointer, length) work without
// naming the element type.
template <typename Element, std::size_t Extent>
Span(Element (&)[Extent]) -> Span<Element>;

template <typename Element, std::size_t Extent>
Span(std::array<Element, Extent>&) -> Span<Element>;

template <typename Element, std::size_t Extent>
Span(const std::array<Element, Extent>&) -> Span<const Element>;

template <typename Element>
Span(Element*, std::size_t) -> Span<Element>;

/// Reinterprets any span as the raw bytes underneath it, for checksums and for
/// handing a structure to the serial layer.
template <typename Element>
[[nodiscard]] Span<const std::byte> asBytes(Span<Element> span) noexcept {
    return Span<const std::byte>(reinterpret_cast<const std::byte*>(span.data()), span.sizeBytes());
}

/// Mutable counterpart of asBytes(), for filling a structure from the wire.
template <typename Element, typename = std::enable_if_t<!std::is_const_v<Element>>>
[[nodiscard]] Span<std::byte> asWritableBytes(Span<Element> span) noexcept {
    return Span<std::byte>(reinterpret_cast<std::byte*>(span.data()), span.sizeBytes());
}

}  // namespace hidswitch::util
