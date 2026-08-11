#pragma once

#include <memory>
#include <type_traits>
#include <utility>

namespace hidswitch::util {

template <typename Signature>
class FunctionRef;

/// A non-owning reference to something callable.
///
/// The firmware needs to pass behaviour around — the action bound to a hotkey,
/// the handler for a message type, the callback a parser emits fields through —
/// but std::function is the wrong tool here: it may allocate, and there is no
/// heap to allocate from once the device is running. FunctionRef stores nothing
/// but a pointer to the callable and a pointer to a thunk that knows how to
/// invoke it, so it is two words wide and allocates never.
///
/// The referenced callable must outlive the FunctionRef. That is trivially true
/// for the way it is used here — passing a lambda into a function that consumes
/// it before returning, or referring to a long-lived object owned by the
/// composition root — but it makes FunctionRef unsuitable for storing a
/// temporary lambda in a member.
template <typename Result, typename... Arguments>
class FunctionRef<Result(Arguments...)> {
public:
    constexpr FunctionRef() noexcept = default;

    constexpr FunctionRef(std::nullptr_t) noexcept {}

    /// Binds to any callable with a compatible signature. The enable_if keeps
    /// this constructor out of overload resolution for copies of FunctionRef
    /// itself, which would otherwise bind here and produce a reference to a
    /// reference.
    template <typename Callable,
              typename Decayed = std::decay_t<Callable>,
              typename = std::enable_if_t<!std::is_same_v<Decayed, FunctionRef> &&
                                          std::is_invocable_r_v<Result, Callable&, Arguments...>>>
    constexpr FunctionRef(Callable&& callable) noexcept
        : callable_(const_cast<void*>(static_cast<const void*>(std::addressof(callable)))),
          thunk_(&invokeTarget<Decayed>) {}

    /// Invokes the referenced callable. Calling an empty FunctionRef is a
    /// programming error; check with operator bool where emptiness is possible.
    Result operator()(Arguments... arguments) const {
        return thunk_(callable_, std::forward<Arguments>(arguments)...);
    }

    /// True when this refers to a callable.
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return thunk_ != nullptr; }

private:
    /// Recovers the concrete callable type that was erased at construction and
    /// forwards the call to it.
    template <typename Callable>
    static Result invokeTarget(void* callable, Arguments... arguments) {
        return (*static_cast<Callable*>(callable))(std::forward<Arguments>(arguments)...);
    }

    using Thunk = Result (*)(void*, Arguments...);

    void* callable_ = nullptr;
    Thunk thunk_ = nullptr;
};

}  // namespace hidswitch::util
