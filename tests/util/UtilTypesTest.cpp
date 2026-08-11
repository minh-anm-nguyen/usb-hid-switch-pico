// Covers the utility layer: the small vocabulary types the rest of the
// firmware is written in terms of. They are worth testing precisely because
// they are used everywhere — a defect here would surface as unrelated
// misbehaviour somewhere far away.

#include <doctest.h>

#include "hidswitch/util/ByteAccess.hpp"
#include "hidswitch/util/EnumFlags.hpp"
#include "hidswitch/util/FunctionRef.hpp"
#include "hidswitch/util/ScopeGuard.hpp"
#include "hidswitch/util/Span.hpp"
#include "hidswitch/util/StaticVector.hpp"
#include "hidswitch/util/StrongType.hpp"
#include "hidswitch/util/Time.hpp"

#include <array>
#include <cstdint>

namespace {

using namespace hidswitch::util;

enum class TestModifier : std::uint8_t {
    LeftControl = 0x01,
    LeftShift   = 0x02,
    LeftAlt     = 0x04,
    RightShift  = 0x20,
};

HIDSWITCH_DECLARE_FLAG_ENUM(TestModifier);

using TestModifiers = EnumFlags<TestModifier>;

struct DistanceTag;
using Distance = StrongType<std::int32_t, DistanceTag>;

}  // namespace

TEST_SUITE("util.types") {

TEST_CASE("Span views a C array without losing its length") {
    std::array<int, 4> values{10, 20, 30, 40};
    Span<int> view(values);

    CHECK(view.size() == 4);
    CHECK(view.sizeBytes() == 4 * sizeof(int));
    CHECK_FALSE(view.empty());
    CHECK(view[0] == 10);
    CHECK(view.front() == 10);
    CHECK(view.back() == 40);
}

TEST_CASE("Span writes through to the viewed storage") {
    std::array<int, 3> values{1, 2, 3};
    Span<int> view(values);

    view[1] = 99;

    CHECK(values[1] == 99);
}

TEST_CASE("Span converts to a const view but not back") {
    std::array<int, 3> values{1, 2, 3};
    Span<int> mutableView(values);
    Span<const int> constView = mutableView;

    CHECK(constView.size() == 3);
    CHECK(constView[2] == 3);

    static_assert(!std::is_convertible_v<Span<const int>, Span<int>>,
                  "constness must not be castable away through Span");
}

TEST_CASE("subspan clamps instead of running past the end") {
    std::array<int, 5> values{0, 1, 2, 3, 4};
    Span<int> view(values);

    SUBCASE("a count beyond the end yields whatever remains") {
        const Span<int> tail = view.subspan(3, 100);
        CHECK(tail.size() == 2);
        CHECK(tail[0] == 3);
    }

    SUBCASE("an offset beyond the end yields an empty span") {
        const Span<int> nothing = view.subspan(99);
        CHECK(nothing.empty());
        CHECK(nothing.size() == 0);
    }

    SUBCASE("first and last are clamped the same way") {
        CHECK(view.first(2).size() == 2);
        CHECK(view.first(50).size() == 5);
        CHECK(view.last(2)[0] == 3);
        CHECK(view.last(50).size() == 5);
    }
}

TEST_CASE("asBytes reinterprets a span as its underlying storage") {
    std::array<std::uint16_t, 2> values{0x1234, 0x5678};
    const Span<const std::byte> bytes = asBytes(Span<const std::uint16_t>(values));

    CHECK(bytes.size() == 4);
    CHECK(static_cast<unsigned>(bytes[0]) == 0x34);
    CHECK(static_cast<unsigned>(bytes[1]) == 0x12);
}

TEST_CASE("FunctionRef calls the referenced lambda without allocating") {
    int captured = 0;
    auto increment = [&captured](int amount) { captured += amount; };

    FunctionRef<void(int)> action = increment;
    action(5);
    action(7);

    CHECK(captured == 12);
    CHECK(static_cast<bool>(action));

    // Two pointers wide and no more: the reason it exists in place of
    // std::function on a device with no heap.
    CHECK(sizeof(action) == 2 * sizeof(void*));
}

TEST_CASE("a default-constructed FunctionRef is empty") {
    const FunctionRef<int()> unset;
    CHECK_FALSE(static_cast<bool>(unset));
}

TEST_CASE("FunctionRef forwards a return value") {
    auto doubler = [](int value) { return value * 2; };
    const FunctionRef<int(int)> action = doubler;

    CHECK(action(21) == 42);
}

TEST_CASE("StrongType keeps distinct quantities apart") {
    constexpr Distance left(30);
    constexpr Distance right(12);

    CHECK((left + right).value() == 42);
    CHECK((left - right).value() == 18);
    CHECK((right * 3).value() == 36);
    CHECK((left / 3).value() == 10);
    CHECK(left > right);
    CHECK(right <= left);
    CHECK(left != right);

    static_assert(!std::is_convertible_v<int, Distance>,
                  "a bare number must not become a typed quantity implicitly");
    static_assert(sizeof(Distance) == sizeof(std::int32_t), "the wrapper must be free");
}

TEST_CASE("time helpers convert to a common microsecond base") {
    CHECK(microseconds(500).value() == 500);
    CHECK(milliseconds(2).value() == 2000);
    CHECK(seconds(3).value() == 3000000);
    CHECK((milliseconds(1) + microseconds(250)).value() == 1250);
}

TEST_CASE("a repetition rate becomes the interval between repetitions") {
    CHECK(intervalFromHertz(1000).value() == 1000);
    CHECK(intervalFromHertz(30).value() == 33333);

    // Zero means "every pass", which the scheduler represents as no delay.
    CHECK(intervalFromHertz(0).value() == 0);
    CHECK(kRunEveryPass.value() == 0);
}

TEST_CASE("EnumFlags combines named values into a mask") {
    constexpr TestModifiers pressed = TestModifier::LeftControl | TestModifier::RightShift;

    CHECK(pressed.raw() == 0x21);
    CHECK(pressed.containsAll(TestModifier::LeftControl));
    CHECK(pressed.containsAll(TestModifier::LeftControl | TestModifier::RightShift));
    CHECK_FALSE(pressed.containsAll(TestModifier::LeftAlt));
    CHECK(pressed.containsAny(TestModifier::LeftAlt | TestModifier::RightShift));
}

TEST_CASE("an empty requirement is satisfied by any mask") {
    // This is what lets a hotkey that names no modifier match regardless of
    // which modifiers happen to be held.
    constexpr TestModifiers nothingRequired;
    constexpr TestModifiers anythingHeld = TestModifier::LeftAlt | TestModifier::LeftShift;

    CHECK(nothingRequired.isEmpty());
    CHECK(anythingHeld.containsAll(nothingRequired));
}

TEST_CASE("EnumFlags removes flags from a mask") {
    TestModifiers held = TestModifier::LeftControl | TestModifier::LeftShift;
    held.remove(TestModifier::LeftShift);

    CHECK(held == TestModifiers(TestModifier::LeftControl));
    CHECK_FALSE(held.containsAny(TestModifier::LeftShift));
}

TEST_CASE("EnumFlags rebuilds from and returns a raw mask") {
    const auto fromWire = TestModifiers::fromRaw(0x06);

    CHECK(fromWire.containsAll(TestModifier::LeftShift | TestModifier::LeftAlt));
    CHECK(fromWire.raw() == 0x06);
}

TEST_CASE("ScopeGuard runs its action when the scope ends") {
    bool released = false;

    {
        const ScopeGuard guard([&released] { released = true; });
        CHECK_FALSE(released);
    }

    CHECK(released);
}

TEST_CASE("a dismissed ScopeGuard does nothing") {
    bool released = false;

    {
        ScopeGuard guard([&released] { released = true; });
        guard.dismiss();
    }

    CHECK_FALSE(released);
}

TEST_CASE("moving a ScopeGuard transfers the duty exactly once") {
    int releaseCount = 0;

    {
        ScopeGuard original([&releaseCount] { ++releaseCount; });
        const ScopeGuard moved(std::move(original));
    }

    CHECK(releaseCount == 1);
}

TEST_CASE("StaticVector tracks its own occupancy") {
    StaticVector<int, 4> values;

    CHECK(values.empty());
    CHECK(values.capacity() == 4);

    CHECK(values.pushBack(7));
    CHECK(values.pushBack(9));

    CHECK(values.size() == 2);
    CHECK(values[0] == 7);
    CHECK(values.back() == 9);
    CHECK(values.contains(7));
    CHECK_FALSE(values.contains(8));
}

TEST_CASE("StaticVector refuses to overflow") {
    StaticVector<int, 2> values;

    CHECK(values.pushBack(1));
    CHECK(values.pushBack(2));
    CHECK(values.isFull());

    // Reported, not performed: a device sending more than was reserved for it
    // is a device to degrade gracefully with.
    CHECK_FALSE(values.pushBack(3));
    CHECK(values.size() == 2);
}

TEST_CASE("StaticVector exposes only the occupied portion") {
    StaticVector<int, 8> values;
    values.pushBack(4);
    values.pushBack(5);

    const Span<const int> view = values.asSpan();

    CHECK(view.size() == 2);
    CHECK(view[1] == 5);

    values.clear();
    CHECK(values.empty());
    CHECK(values.asSpan().empty());
}

TEST_CASE("integers are read back little-endian from a byte buffer") {
    const std::array<std::byte, 6> buffer{std::byte{0x78}, std::byte{0x56}, std::byte{0x34},
                                          std::byte{0x12}, std::byte{0xFF}, std::byte{0xFF}};
    const Span<const std::byte> view(buffer);

    CHECK(readLittleEndian<std::uint8_t>(view, 0) == 0x78);
    CHECK(readLittleEndian<std::uint16_t>(view, 0) == 0x5678);
    CHECK(readLittleEndian<std::uint32_t>(view, 0) == 0x12345678U);
    CHECK(readLittleEndian<std::int16_t>(view, 4) == -1);
}

TEST_CASE("a read that would run past the end yields zero") {
    const std::array<std::byte, 2> buffer{std::byte{0xAA}, std::byte{0xBB}};
    const Span<const std::byte> view(buffer);

    CHECK(readLittleEndian<std::uint32_t>(view, 0) == 0);
    CHECK(readLittleEndian<std::uint16_t>(view, 1) == 0);
}

TEST_CASE("integers round-trip through a byte buffer") {
    std::array<std::byte, 8> buffer{};
    const Span<std::byte> view(buffer);

    writeLittleEndian<std::uint32_t>(view, 0, 0xDEADBEEFU);
    writeLittleEndian<std::uint16_t>(view, 4, 0x1234);

    CHECK(static_cast<unsigned>(buffer[0]) == 0xEF);
    CHECK(static_cast<unsigned>(buffer[3]) == 0xDE);
    CHECK(readLittleEndian<std::uint32_t>(view, 0) == 0xDEADBEEFU);
    CHECK(readLittleEndian<std::uint16_t>(view, 4) == 0x1234);
}

TEST_CASE("a write that would run past the end changes nothing") {
    std::array<std::byte, 3> buffer{};
    const Span<std::byte> view(buffer);

    writeLittleEndian<std::uint32_t>(view, 0, 0xFFFFFFFFU);

    CHECK(static_cast<unsigned>(buffer[0]) == 0);
    CHECK(static_cast<unsigned>(buffer[2]) == 0);
}

TEST_CASE("trivially copyable objects round-trip through a byte buffer") {
    struct Record {
        std::uint16_t identifier;
        std::uint8_t flags;
    };

    std::array<std::byte, 8> buffer{};
    const Record written{0xABCD, 0x0F};

    CHECK(writeObject(Span<std::byte>(buffer), 1, written));

    Record recovered{};
    CHECK(readObject(Span<const std::byte>(buffer), 1, recovered));
    CHECK(recovered.identifier == 0xABCD);
    CHECK(recovered.flags == 0x0F);
}

}  // TEST_SUITE("util.types")
