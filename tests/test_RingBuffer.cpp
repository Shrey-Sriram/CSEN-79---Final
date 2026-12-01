// Unit tests for include/team6/RingBuffer.h
#include "doctest/doctest.h"
#include "team6/RingBuffer.h"

#include <string>
#include <vector>

namespace {

    // Copies out every kept item, oldest first
    template <class T>
    std::vector<T> contents(const team6::RingBuffer<T>& ring) {
        std::vector<T> items;
        for (std::size_t i = 0; i < ring.size(); ++i)
            items.push_back(ring.at_oldest(i));
        return items;
    }

} // namespace

TEST_CASE("RingBuffer: empty buffer") {
    team6::RingBuffer<int> ring(3);
    CHECK(ring.empty());
    CHECK(ring.size() == 0);
    CHECK(ring.capacity() == 3);
    CHECK(ring.check_invariants());
}

TEST_CASE("RingBuffer: one element") {
    team6::RingBuffer<int> ring(3);
    ring.push(7);
    CHECK_FALSE(ring.empty());
    CHECK(ring.size() == 1);
    CHECK(ring.at_oldest(0) == 7);
    CHECK(ring.check_invariants());
}

TEST_CASE("RingBuffer: fills up to capacity, oldest first") {
    team6::RingBuffer<int> ring(3);
    for (int value : {1, 2, 3}) {
        ring.push(value);
        CHECK(ring.check_invariants());
    }
    CHECK(ring.size() == 3);
    CHECK(contents(ring) == std::vector<int>{1, 2, 3});
}

TEST_CASE("RingBuffer: overwrites the oldest after wrapping around") {
    team6::RingBuffer<int> ring(3);
    for (int value = 1; value <= 8; ++value) {
        ring.push(value);
        CHECK(ring.check_invariants());
        CHECK(ring.size() <= ring.capacity());
    }
    CHECK(ring.size() == 3);
    CHECK(contents(ring) == std::vector<int>{6, 7, 8});
}

TEST_CASE("RingBuffer: duplicates are kept as separate items") {
    team6::RingBuffer<int> ring(4);
    for (int value : {5, 5, 5})
        ring.push(value);
    CHECK(contents(ring) == std::vector<int>{5, 5, 5});
}

TEST_CASE("RingBuffer: capacity 1 keeps only the newest") {
    team6::RingBuffer<std::string> ring(1);
    ring.push("a");
    ring.push("b");
    CHECK(ring.size() == 1);
    CHECK(ring.at_oldest(0) == "b");
    CHECK(ring.check_invariants());
}

TEST_CASE("RingBuffer: capacity 0 ignores pushes") {
    team6::RingBuffer<int> ring(0);
    ring.push(1);
    CHECK(ring.empty());
    CHECK(ring.check_invariants());
}

TEST_CASE("RingBuffer: copy constructor makes an independent deep copy") {
    team6::RingBuffer<std::string> original(2);
    original.push("x");
    original.push("y");
    original.push("z"); // wrapped: keeps y, z

    team6::RingBuffer<std::string> copy(original);
    CHECK(contents(copy) == std::vector<std::string>{"y", "z"});

    copy.push("w");
    CHECK(contents(copy) == std::vector<std::string>{"z", "w"});
    CHECK(contents(original) == std::vector<std::string>{"y", "z"}); // unchanged
    CHECK(copy.check_invariants());
    CHECK(original.check_invariants());
}

TEST_CASE("RingBuffer: copy assignment replaces contents and capacity") {
    team6::RingBuffer<int> source(3);
    for (int value : {1, 2, 3, 4})
        source.push(value); // keeps 2, 3, 4

    team6::RingBuffer<int> target(1);
    target.push(99);
    target = source;
    CHECK(target.capacity() == 3);
    CHECK(contents(target) == std::vector<int>{2, 3, 4});

    source.push(5);
    CHECK(contents(target) == std::vector<int>{2, 3, 4}); // independent of source
    CHECK(target.check_invariants());
}

TEST_CASE("RingBuffer: self-assignment leaves it unchanged") {
    team6::RingBuffer<int> ring(2);
    ring.push(1);
    ring.push(2);
    ring.push(3);

    team6::RingBuffer<int>& same = ring;
    ring = same;
    CHECK(contents(ring) == std::vector<int>{2, 3});
    CHECK(ring.check_invariants());
}

TEST_CASE("RingBuffer: counters can be read and reset") {
    team6::RingBuffer<int> ring(2);
    CHECK(ring.stats().allocations == 1);
    ring.push(1);
    ring.push(2);
    ring.push(3); // overwrites 1
    CHECK(ring.stats().moves == 3);
    CHECK(ring.stats().extra.at("overwrites") == 1);
    (void)ring.at_oldest(0);
    (void)ring.at_oldest(1);
    CHECK(ring.stats().visits == 2);

    ring.reset_stats();
    CHECK(ring.stats().allocations == 0);
    CHECK(ring.stats().moves == 0);
    CHECK(ring.stats().visits == 0);
    CHECK(ring.stats().extra.empty());
}
