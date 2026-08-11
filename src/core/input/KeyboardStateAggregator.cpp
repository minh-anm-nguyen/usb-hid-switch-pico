#include "hidswitch/core/input/KeyboardStateAggregator.hpp"

namespace hidswitch::core::input {

namespace {

/// Folds one source's state into the report being assembled.
void mergeInto(KeyboardReport& destination, const KeyboardReport& source) noexcept {
    destination.addModifiers(source.modifiers());

    for (std::size_t slot = 0; slot < KeyboardReport::kKeycodeCapacity; ++slot) {
        // addKeycode refuses duplicates and empty slots, so nothing here needs
        // to test for either.
        destination.addKeycode(source.keycodeAt(slot));
    }
}

}  // namespace

bool KeyboardStateAggregator::recordLocalKeyboard(std::size_t slot,
                                                  const KeyboardReport& report) noexcept {
    if (slot >= kLocalKeyboardCapacity) {
        return false;
    }

    localStates_[slot] = report;
    return true;
}

void KeyboardStateAggregator::recordPeerKeyboards(const KeyboardReport& report) noexcept {
    peerState_ = report;
}

KeyboardReport KeyboardStateAggregator::combined() const noexcept {
    KeyboardReport merged;

    for (const KeyboardReport& state : localStates_) {
        mergeInto(merged, state);
    }

    mergeInto(merged, peerState_);

    return merged;
}

const KeyboardReport& KeyboardStateAggregator::localKeyboard(std::size_t slot) const noexcept {
    if (slot >= kLocalKeyboardCapacity) {
        // An out-of-range slot answers with the peer's state only because it is
        // a report that exists; callers are expected to stay in range, and
        // recordLocalKeyboard refuses to write here in the first place.
        static const KeyboardReport empty;
        return empty;
    }

    return localStates_[slot];
}

void KeyboardStateAggregator::releaseAll() noexcept {
    for (KeyboardReport& state : localStates_) {
        state.clear();
    }

    peerState_.clear();
}

bool KeyboardStateAggregator::isIdle() const noexcept {
    for (const KeyboardReport& state : localStates_) {
        if (!state.isEmpty()) {
            return false;
        }
    }

    return peerState_.isEmpty();
}

}  // namespace hidswitch::core::input
