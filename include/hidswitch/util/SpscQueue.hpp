#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace hidswitch::util {

/// A queue with exactly one producer and exactly one consumer, and no locks.
///
/// That restriction is what makes it safe without locking, and it is the
/// restriction this firmware naturally satisfies: input is produced on the core
/// that talks to the keyboard and consumed on the core that talks to the
/// computer, packets are produced by whatever decides to send one and consumed
/// by the transmit task. One writer, one reader, in every case.
///
/// Locking instead would mean one core spinning while the other holds a lock,
/// on a part where the two cores share a memory bus and the one being blocked
/// is servicing USB with a deadline measured in microseconds.
///
/// The two indices are only ever written by one side each: the producer moves
/// the write index and reads the read index, the consumer does the reverse.
/// Release and acquire ordering around them is what makes the element data
/// visible to the other core, and is the whole of the synchronisation.
///
/// One slot is always left empty so that a full queue and an empty one are
/// distinguishable without a separate count that both sides would have to write.
template <typename Element, std::size_t Capacity>
class SpscQueue {
    static_assert(Capacity >= 2, "a queue needs room for at least one element plus the empty slot");
    static_assert((Capacity & (Capacity - 1)) == 0, "the capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<Element>,
                  "elements are copied between cores and must not own anything");

public:
    /// Elements the queue can hold, which is one less than its storage.
    static constexpr std::size_t kUsableCapacity = Capacity - 1;

    SpscQueue() = default;

    /// Adds an element. Returns false when the queue is full, leaving it
    /// unchanged.
    ///
    /// Callers treat a refusal as "try again shortly" rather than as an error:
    /// dropping input silently is how a key gets stuck.
    [[nodiscard]] bool tryPush(const Element& element) noexcept {
        const std::size_t writeIndex = writeIndex_.load(std::memory_order_relaxed);
        const std::size_t nextIndex = (writeIndex + 1) & kIndexMask;

        if (nextIndex == readIndex_.load(std::memory_order_acquire)) {
            return false;
        }

        storage_[writeIndex] = element;

        // Publishes the element before the index that reveals it, so the
        // consumer cannot see a slot it is allowed to read before the data is
        // actually there.
        writeIndex_.store(nextIndex, std::memory_order_release);

        return true;
    }

    /// Reads the front element without removing it.
    ///
    /// Separate from removal because sending can fail: the report is looked at,
    /// offered to the computer, and only dropped from the queue once the
    /// computer has taken it.
    [[nodiscard]] bool tryPeek(Element& destination) const noexcept {
        const std::size_t readIndex = readIndex_.load(std::memory_order_relaxed);

        if (readIndex == writeIndex_.load(std::memory_order_acquire)) {
            return false;
        }

        destination = storage_[readIndex];

        return true;
    }

    /// Removes the front element.
    [[nodiscard]] bool tryPop() noexcept {
        const std::size_t readIndex = readIndex_.load(std::memory_order_relaxed);

        if (readIndex == writeIndex_.load(std::memory_order_acquire)) {
            return false;
        }

        readIndex_.store((readIndex + 1) & kIndexMask, std::memory_order_release);

        return true;
    }

    /// Reads and removes in one step, for consumers that cannot fail.
    [[nodiscard]] bool tryPop(Element& destination) noexcept {
        if (!tryPeek(destination)) {
            return false;
        }

        return tryPop();
    }

    [[nodiscard]] bool isEmpty() const noexcept {
        return readIndex_.load(std::memory_order_acquire) ==
               writeIndex_.load(std::memory_order_acquire);
    }

    [[nodiscard]] bool isFull() const noexcept {
        const std::size_t nextIndex = (writeIndex_.load(std::memory_order_acquire) + 1) & kIndexMask;
        return nextIndex == readIndex_.load(std::memory_order_acquire);
    }

    /// How many elements are waiting. A snapshot: the other side may add or
    /// remove one the instant it is read, so it is for diagnostics rather than
    /// for deciding anything.
    [[nodiscard]] std::size_t size() const noexcept {
        const std::size_t writeIndex = writeIndex_.load(std::memory_order_acquire);
        const std::size_t readIndex = readIndex_.load(std::memory_order_acquire);

        return (writeIndex - readIndex) & kIndexMask;
    }

    /// Discards everything waiting. Only safe to call when the producer is
    /// known to be idle, which is true at start-up and when the link is being
    /// reset.
    void clear() noexcept {
        readIndex_.store(writeIndex_.load(std::memory_order_acquire), std::memory_order_release);
    }

private:
    static constexpr std::size_t kIndexMask = Capacity - 1;

    std::array<Element, Capacity> storage_{};

    /// Written only by the producer.
    std::atomic<std::size_t> writeIndex_{0};

    /// Written only by the consumer.
    std::atomic<std::size_t> readIndex_{0};
};

}  // namespace hidswitch::util
