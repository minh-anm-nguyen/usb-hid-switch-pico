#include "hidswitch/core/input/HotkeyRegistry.hpp"

namespace hidswitch::core::input {

bool HotkeyRegistry::add(HotkeyCombination combination, HotkeyOptions options,
                         ActionFunction action, void* receiver, std::string_view name) noexcept {
    // A combination requiring nothing is satisfied by every report, including
    // the empty one sent to release all keys, so it would fire continuously.
    if (!combination.isValid() || action == nullptr) {
        return false;
    }

    return bindings_.pushBack(Binding{combination, options, action, receiver, name});
}

const HotkeyRegistry::Binding* HotkeyRegistry::findMatch(const KeyboardReport& report) const noexcept {
    const Binding* best = nullptr;
    unsigned bestSpecificity = 0;

    for (const Binding& candidate : bindings_) {
        if (!candidate.combination().isSatisfiedBy(report)) {
            continue;
        }

        const unsigned specificity = candidate.combination().specificity();

        // Strictly greater, so that a tie leaves the earlier registration in
        // place and the order in the composition root remains the tiebreaker.
        if (best == nullptr || specificity > bestSpecificity) {
            best = &candidate;
            bestSpecificity = specificity;
        }
    }

    return best;
}

}  // namespace hidswitch::core::input
