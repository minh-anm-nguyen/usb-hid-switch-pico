#pragma once

#include <type_traits>

namespace hidswitch::util {

/// A set of bit flags drawn from a scoped enumeration.
///
/// Keyboard modifiers, LED states and HID item attributes are all bit masks.
/// Written as plain integers they lose every trace of what they are, and two
/// unrelated masks can be combined without complaint. Written as a scoped
/// enumeration they gain a type but lose the bitwise operators. EnumFlags keeps
/// both: the values stay named and typed, while the set of them supports the
/// operations a mask needs.
template <typename Enum>
class EnumFlags {
    static_assert(std::is_enum_v<Enum>, "EnumFlags is built on an enumeration");

public:
    using EnumType = Enum;
    using UnderlyingType = std::underlying_type_t<Enum>;

    constexpr EnumFlags() noexcept = default;

    /// A set holding exactly the given flag.
    constexpr EnumFlags(Enum flag) noexcept : bits_(static_cast<UnderlyingType>(flag)) {}

    /// Rebuilds a set from a raw mask, for the boundaries where the bits arrive
    /// as a number: a HID report byte, a hardware register.
    [[nodiscard]] static constexpr EnumFlags fromRaw(UnderlyingType bits) noexcept {
        EnumFlags flags;
        flags.bits_ = bits;
        return flags;
    }

    /// The raw mask, for handing back to those same boundaries.
    [[nodiscard]] constexpr UnderlyingType raw() const noexcept { return bits_; }

    /// True when every flag in `required` is present. An empty `required` is
    /// vacuously satisfied, which is what makes a hotkey with no modifiers
    /// match any modifier state.
    [[nodiscard]] constexpr bool containsAll(EnumFlags required) const noexcept {
        return (bits_ & required.bits_) == required.bits_;
    }

    /// True when at least one flag in `candidates` is present.
    [[nodiscard]] constexpr bool containsAny(EnumFlags candidates) const noexcept {
        return (bits_ & candidates.bits_) != UnderlyingType{0};
    }

    /// True when no flag is set at all.
    [[nodiscard]] constexpr bool isEmpty() const noexcept { return bits_ == UnderlyingType{0}; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return !isEmpty(); }

    constexpr EnumFlags& operator|=(EnumFlags other) noexcept {
        bits_ = static_cast<UnderlyingType>(bits_ | other.bits_);
        return *this;
    }

    constexpr EnumFlags& operator&=(EnumFlags other) noexcept {
        bits_ = static_cast<UnderlyingType>(bits_ & other.bits_);
        return *this;
    }

    /// Removes every flag in `other` from this set.
    constexpr EnumFlags& remove(EnumFlags other) noexcept {
        bits_ = static_cast<UnderlyingType>(bits_ & static_cast<UnderlyingType>(~other.bits_));
        return *this;
    }

    friend constexpr EnumFlags operator|(EnumFlags left, EnumFlags right) noexcept {
        return left |= right;
    }

    friend constexpr EnumFlags operator&(EnumFlags left, EnumFlags right) noexcept {
        return left &= right;
    }

    friend constexpr bool operator==(EnumFlags left, EnumFlags right) noexcept {
        return left.bits_ == right.bits_;
    }

    friend constexpr bool operator!=(EnumFlags left, EnumFlags right) noexcept {
        return !(left == right);
    }

private:
    UnderlyingType bits_{};
};

}  // namespace hidswitch::util

/// Gives a scoped enumeration the operators that combine two of its values into
/// a flag set, so that call sites can be written as `Modifier::LeftControl |
/// Modifier::LeftShift`.
///
/// This has to be a macro. The operators must be declared in the same namespace
/// as the enumeration for argument-dependent lookup to find them when both
/// operands are plain enumerators; a template defined next to EnumFlags itself
/// would never be considered. Mixed expressions, where one side is already a
/// flag set, resolve through EnumFlags' own operators and need nothing here.
///
/// Invoke at namespace scope, immediately after the enumeration it refers to.
#define HIDSWITCH_DECLARE_FLAG_ENUM(EnumType)                                                      \
    [[nodiscard]] constexpr ::hidswitch::util::EnumFlags<EnumType> operator|(                      \
        EnumType left, EnumType right) noexcept {                                                  \
        return ::hidswitch::util::EnumFlags<EnumType>(left) |                                      \
               ::hidswitch::util::EnumFlags<EnumType>(right);                                      \
    }                                                                                              \
                                                                                                   \
    [[nodiscard]] constexpr ::hidswitch::util::EnumFlags<EnumType> operator&(                      \
        EnumType left, EnumType right) noexcept {                                                  \
        return ::hidswitch::util::EnumFlags<EnumType>(left) &                                      \
               ::hidswitch::util::EnumFlags<EnumType>(right);                                      \
    }                                                                                              \
                                                                                                   \
    static_assert(::std::is_enum_v<EnumType>, #EnumType " must be an enumeration")
