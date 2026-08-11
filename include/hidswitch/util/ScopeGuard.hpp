#pragma once

#include <type_traits>
#include <utility>

namespace hidswitch::util {

/// Runs an action when control leaves the enclosing scope.
///
/// Several operations in the firmware have to be undone on every path out of a
/// block: interrupts disabled around a flash write must be restored, a chip
/// select driven low must be released, a busy flag raised must be cleared. In C
/// that duty is discharged by remembering to write the matching call before
/// each return, which is exactly the kind of bookkeeping that rots when the
/// function grows a new early exit. Pairing the action with a scope makes the
/// undo automatic instead.
///
/// The guard can be dismissed when the action turns out not to be needed —
/// typically when an operation succeeded and the rollback should not run.
template <typename OnScopeExit>
class ScopeGuard {
    static_assert(std::is_invocable_v<OnScopeExit&>, "the exit action must be callable");

public:
    constexpr explicit ScopeGuard(OnScopeExit action) noexcept
        : action_(std::move(action)), active_(true) {}

    ScopeGuard(const ScopeGuard&) = delete;
    ScopeGuard& operator=(const ScopeGuard&) = delete;
    ScopeGuard& operator=(ScopeGuard&&) = delete;

    /// Moving transfers the duty, leaving the source dismissed so the action
    /// runs exactly once.
    constexpr ScopeGuard(ScopeGuard&& other) noexcept
        : action_(std::move(other.action_)), active_(other.active_) {
        other.active_ = false;
    }

    ~ScopeGuard() {
        if (active_) {
            action_();
        }
    }

    /// Cancels the pending action.
    constexpr void dismiss() noexcept { active_ = false; }

private:
    OnScopeExit action_;
    bool active_;
};

template <typename OnScopeExit>
ScopeGuard(OnScopeExit) -> ScopeGuard<OnScopeExit>;

}  // namespace hidswitch::util
