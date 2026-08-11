// Covers the queue that carries input between the two cores.
//
// Its correctness under genuine concurrency cannot be settled by a test — that
// rests on the memory ordering, and on the single-producer, single-consumer
// restriction the type documents. What can be settled is everything else: that
// nothing is lost, reordered or duplicated, that a full queue refuses rather
// than overwrites, and that the peek-then-pop split behaves the way the
// report-sending path relies on.

#include <doctest.h>

#include "hidswitch/util/SpscQueue.hpp"

#include <cstdint>
#include <thread>
#include <vector>

namespace {

using hidswitch::util::SpscQueue;

}  // namespace

TEST_SUITE("util.spsc-queue") {

TEST_CASE("a fresh queue is empty") {
    const SpscQueue<int, 8> queue;

    CHECK(queue.isEmpty());
    CHECK_FALSE(queue.isFull());
    CHECK(queue.size() == 0);
}

TEST_CASE("elements come out in the order they went in") {
    SpscQueue<int, 8> queue;

    for (int value = 1; value <= 5; ++value) {
        REQUIRE(queue.tryPush(value));
    }

    for (int expected = 1; expected <= 5; ++expected) {
        int received = 0;
        REQUIRE(queue.tryPop(received));
        CHECK(received == expected);
    }

    CHECK(queue.isEmpty());
}

TEST_CASE("one slot is reserved so full and empty stay distinguishable") {
    // Without it the two states share an index arrangement, and telling them
    // apart would need a count both sides write to.
    SpscQueue<int, 4> queue;

    CHECK(queue.kUsableCapacity == 3);

    CHECK(queue.tryPush(1));
    CHECK(queue.tryPush(2));
    CHECK(queue.tryPush(3));

    CHECK(queue.isFull());
    CHECK(queue.size() == 3);
}

TEST_CASE("a full queue refuses rather than overwriting") {
    // Dropping the oldest input silently is how a key gets stuck: the press
    // would be discarded and the release delivered.
    SpscQueue<int, 4> queue;

    REQUIRE(queue.tryPush(1));
    REQUIRE(queue.tryPush(2));
    REQUIRE(queue.tryPush(3));

    CHECK_FALSE(queue.tryPush(4));

    int received = 0;
    REQUIRE(queue.tryPop(received));
    CHECK(received == 1);
}

TEST_CASE("an empty queue yields nothing") {
    SpscQueue<int, 4> queue;
    int received = 99;

    CHECK_FALSE(queue.tryPop(received));
    CHECK_FALSE(queue.tryPeek(received));
    CHECK_FALSE(queue.tryPop());
    CHECK(received == 99);
}

TEST_CASE("peeking leaves the element in place") {
    // What the report path depends on: a report is looked at, offered to the
    // computer, and only dropped once the computer has taken it. A computer
    // that is busy must not cost a keystroke.
    SpscQueue<int, 4> queue;
    REQUIRE(queue.tryPush(42));

    int first = 0;
    int second = 0;

    CHECK(queue.tryPeek(first));
    CHECK(queue.tryPeek(second));
    CHECK(first == 42);
    CHECK(second == 42);
    CHECK(queue.size() == 1);

    CHECK(queue.tryPop());
    CHECK(queue.isEmpty());
}

TEST_CASE("the queue keeps working after wrapping many times") {
    SpscQueue<int, 4> queue;

    for (int round = 0; round < 1000; ++round) {
        REQUIRE(queue.tryPush(round));

        int received = 0;
        REQUIRE(queue.tryPop(received));
        CHECK(received == round);
    }
}

TEST_CASE("clearing discards everything waiting") {
    SpscQueue<int, 8> queue;

    REQUIRE(queue.tryPush(1));
    REQUIRE(queue.tryPush(2));

    queue.clear();

    CHECK(queue.isEmpty());
    CHECK(queue.size() == 0);
}

TEST_CASE("nothing is lost when a producer and a consumer run at once") {
    // Not a proof — the ordering guarantees are what the correctness rests on —
    // but it does catch an index or mask that is simply wrong, which no
    // single-threaded test would.
    constexpr int kCount = 200'000;
    SpscQueue<std::uint32_t, 64> queue;

    std::vector<std::uint32_t> received;
    received.reserve(kCount);

    std::thread consumer([&queue, &received] {
        while (received.size() < kCount) {
            std::uint32_t value = 0;

            if (queue.tryPop(value)) {
                received.push_back(value);
            }
        }
    });

    for (int value = 0; value < kCount;) {
        if (queue.tryPush(static_cast<std::uint32_t>(value))) {
            ++value;
        }
    }

    consumer.join();

    REQUIRE(received.size() == kCount);

    for (int index = 0; index < kCount; ++index) {
        REQUIRE(received[static_cast<std::size_t>(index)] == static_cast<std::uint32_t>(index));
    }
}

}  // TEST_SUITE("util.spsc-queue")
