#include "doctest/doctest.h"
#include "team6/DList.h"

#include <utility>
#include <vector>

TEST_CASE("DList: empty operations and reuse") {
    team6::DList<int> list;
    CHECK(list.empty());
    CHECK(list.size() == 0);
    CHECK(list.front() == nullptr);
    CHECK(list.back() == nullptr);
    CHECK_FALSE(list.pop_front().has_value());
    CHECK_FALSE(list.pop_back().has_value());
    CHECK_FALSE(list.erase(nullptr));
    CHECK(list.check_invariants());
    list.clear();
    list.push_back(100);
    REQUIRE(list.front() != nullptr);
    CHECK(*list.front() == 100);
    CHECK(list.size() == 1);
    CHECK(list.check_invariants());
}

TEST_CASE("DList: push at both ends and erase a middle handle") {
    team6::DList<int> list;
    auto* middle = list.push_back(10);
    CHECK(list.check_invariants());
    list.push_back(20);
    CHECK(list.check_invariants());
    list.push_front(5);
    CHECK(list.check_invariants());
    REQUIRE(list.front() != nullptr);
    REQUIRE(list.back() != nullptr);
    CHECK(*list.front() == 5);
    CHECK(*list.back() == 20);
    CHECK(list.size() == 3);
    REQUIRE(list.erase(middle));
    CHECK(list.size() == 2);
    CHECK(list.check_invariants());
    auto front = list.pop_front();
    REQUIRE(front.has_value());
    CHECK(*front == 5);
    CHECK(list.check_invariants());
    auto back = list.pop_back();
    REQUIRE(back.has_value());
    CHECK(*back == 20);
    CHECK(list.empty());
    CHECK(list.check_invariants());
}

TEST_CASE("DList: common handle type and for_each visit values in order") {
    team6::DList<int> list;
    team6::DList<int>::handle_type first = list.push_back(4);
    list.push_back(8);
    list.push_back(12);

    std::vector<int> values;
    list.for_each([&](int value) { values.push_back(value); });
    const std::vector<int> expected{4, 8, 12};

    CHECK(first != nullptr);
    CHECK(values == expected);
    CHECK(list.stats().visits == 3);
    CHECK(list.check_invariants());
}

TEST_CASE("DList: erase first last and only nodes") {
    team6::DList<int> list;
    auto* first = list.push_back(1);
    auto* middle = list.push_back(2);
    auto* last = list.push_back(3);
    REQUIRE(list.erase(first));
    CHECK(list.check_invariants());
    REQUIRE(list.front() != nullptr);
    CHECK(*list.front() == 2);
    REQUIRE(list.erase(last));
    CHECK(list.check_invariants());
    CHECK(list.size() == 1);
    REQUIRE(list.back() != nullptr);
    CHECK(*list.back() == 2);
    REQUIRE(list.erase(middle));
    CHECK(list.empty());
    CHECK(list.front() == nullptr);
    CHECK(list.back() == nullptr);
    CHECK(list.check_invariants());
}

TEST_CASE("DList: pop the only node from either end") {
    team6::DList<int> list;
    list.push_front(7);
    auto front = list.pop_front();
    REQUIRE(front.has_value());
    CHECK(*front == 7);
    CHECK(list.empty());
    CHECK(list.check_invariants());
    list.push_back(8);
    auto back = list.pop_back();
    REQUIRE(back.has_value());
    CHECK(*back == 8);
    CHECK(list.empty());
    CHECK(list.check_invariants());
}

TEST_CASE("DList: duplicate values have distinct removable handles") {
    team6::DList<int> list;
    auto* first = list.push_back(7);
    auto* second = list.push_back(7);
    CHECK(first != second);
    CHECK(list.find(7) == first);
    REQUIRE(list.erase(first));
    CHECK(list.size() == 1);
    CHECK(list.find(7) == second);
    CHECK(list.find(99) == nullptr);
    CHECK(list.check_invariants());
}

TEST_CASE("DList: copying creates independent nodes") {
    team6::DList<int> original;
    original.push_back(1);
    original.push_back(2);
    team6::DList<int> copied(original);
    team6::DList<int> assigned;
    assigned.push_back(99);
    assigned = original;
    CHECK(copied.first_node() != original.first_node());
    CHECK(assigned.first_node() != original.first_node());
    original.clear();
    REQUIRE(copied.front() != nullptr);
    REQUIRE(assigned.back() != nullptr);
    CHECK(*copied.front() == 1);
    CHECK(*assigned.back() == 2);
    CHECK(copied.size() == 2);
    CHECK(assigned.size() == 2);
    CHECK(original.check_invariants());
    CHECK(copied.check_invariants());
    CHECK(assigned.check_invariants());
    auto& same_object = assigned;
    assigned = same_object;
    CHECK(assigned.size() == 2);
    CHECK(assigned.check_invariants());
}

TEST_CASE("DList: moving transfers nodes and leaves source reusable") {
    team6::DList<int> original;
    original.push_back(1);
    original.push_back(2);
    team6::DList<int> moved(std::move(original));
    CHECK(original.empty());
    CHECK(original.check_invariants());
    CHECK(moved.size() == 2);
    CHECK(moved.check_invariants());
    original.push_back(3);
    CHECK(original.size() == 1);
    CHECK(original.check_invariants());
    team6::DList<int> assigned;
    assigned.push_back(99);
    assigned = std::move(moved);
    CHECK(moved.empty());
    CHECK(moved.check_invariants());
    CHECK(assigned.size() == 2);
    REQUIRE(assigned.front() != nullptr);
    CHECK(*assigned.front() == 1);
    CHECK(assigned.check_invariants());
    auto& same_object = assigned;
    assigned = std::move(same_object);
    CHECK(assigned.size() == 2);
    CHECK(assigned.check_invariants());
}

TEST_CASE("DList: counters can be read and reset") {
    team6::DList<int> list;
    list.push_back(1);
    list.push_back(2);
    REQUIRE(list.find(2) != nullptr);
#if KIT_COUNTERS_ENABLED
    CHECK(list.stats().allocations >= 2);
    CHECK(list.stats().comparisons > 0);
    CHECK(list.stats().visits > 0);
#endif
    list.reset_stats();
    CHECK(list.stats().allocations == 0);
    CHECK(list.stats().comparisons == 0);
    CHECK(list.stats().visits == 0);
    CHECK(list.stats().moves == 0);
    CHECK(list.check_invariants());
}
