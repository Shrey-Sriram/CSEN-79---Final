// Unit tests for the three STL wrapper classes (StlList, StlMap, StlTrie).
// The hand-built DList, AvlTree and TopicTrie must pass the same checks, so
// the checks only use the shared interface.
#include "doctest/doctest.h"
#include "team6/StlList.h"
#include "team6/StlMap.h"
#include "team6/StlTrie.h"

#include <string>
#include <vector>

using team6::StlList;
using team6::StlMap;
using team6::StlTrie;

namespace {

// A key with only operator<, like the PriceKey: sorts neg_threshold ascending, then id.
struct OnlyLess {
    long long neg;
    unsigned long long id;
    bool operator<(const OnlyLess& other) const {
        return neg != other.neg ? neg < other.neg : id < other.id;
    }
};

template <class List>
std::vector<int> contents(const List& list) {
    std::vector<int> out;
    list.for_each([&](int value) { out.push_back(value); });
    return out;
}

}  // namespace

// ---------------------------------------------------------------------------
// StlList (the DList interface)
// ---------------------------------------------------------------------------

TEST_CASE("StlList: empty list") {
    StlList<int> list;
    CHECK(list.empty());
    CHECK(list.size() == 0);
    CHECK(contents(list).empty());
    CHECK(list.check_invariants());
}

TEST_CASE("StlList: push_back keeps insertion order") {
    StlList<int> list;
    list.push_back(1);
    list.push_back(2);
    list.push_back(3);
    CHECK(contents(list) == std::vector<int>{1, 2, 3});
    CHECK(list.size() == 3);
    CHECK(list.front() == 1);
    CHECK(list.back() == 3);
    CHECK(list.check_invariants());
}

TEST_CASE("StlList: a handle points at its own element") {
    StlList<int> list;
    auto first = list.push_back(10);
    auto second = list.push_back(20);
    CHECK(*first == 10);
    CHECK(*second == 20);
}

TEST_CASE("StlList: erase first, middle, last and only element") {
    StlList<int> list;
    auto a = list.push_back(1);
    auto b = list.push_back(2);
    auto c = list.push_back(3);
    auto d = list.push_back(4);

    list.erase(b);                                       // middle
    CHECK(contents(list) == std::vector<int>{1, 3, 4});
    list.erase(a);                                       // first
    CHECK(contents(list) == std::vector<int>{3, 4});
    list.erase(d);                                       // last
    CHECK(contents(list) == std::vector<int>{3});
    CHECK(*c == 3);                                      // other handles stay valid
    list.erase(c);                                       // only element
    CHECK(list.empty());
    CHECK(list.check_invariants());
}

TEST_CASE("StlList: duplicate values get separate handles") {
    StlList<int> list;
    auto first = list.push_back(7);
    list.push_back(7);
    list.erase(first);
    CHECK(contents(list) == std::vector<int>{7});
}

TEST_CASE("StlList: clear and reuse after empty") {
    StlList<int> list;
    list.push_back(1);
    list.push_back(2);
    list.clear();
    CHECK(list.empty());
    list.push_back(9);
    CHECK(contents(list) == std::vector<int>{9});
    CHECK(list.front() == 9);
    CHECK(list.back() == 9);
}

TEST_CASE("StlList: counters count pushes and visits, and reset to zero") {
    StlList<int>::reset_stats();
    StlList<int> list;
    list.push_back(1);
    list.push_back(2);
    list.for_each([](int) {});
    CHECK(StlList<int>::stats().allocations == 2);
    CHECK(StlList<int>::stats().visits == 2);
    StlList<int>::reset_stats();
    CHECK(StlList<int>::stats().allocations == 0);
    CHECK(StlList<int>::stats().visits == 0);
}

// ---------------------------------------------------------------------------
// StlMap (the AvlTree interface)
// ---------------------------------------------------------------------------

TEST_CASE("StlMap: empty map") {
    StlMap<int, int> map;
    CHECK(map.empty());
    CHECK(map.size() == 0);
    CHECK(map.find(1) == nullptr);
    CHECK_FALSE(map.erase(1));
    CHECK(map.check_invariants());
}

TEST_CASE("StlMap: insert, find and duplicate keys") {
    StlMap<int, int> map;
    CHECK(map.insert(5, 50));
    CHECK_FALSE(map.insert(5, 99));          // duplicate: refused, value unchanged
    CHECK(map.size() == 1);
    REQUIRE(map.find(5) != nullptr);
    CHECK(*map.find(5) == 50);
    CHECK(map.find(4) == nullptr);
}

TEST_CASE("StlMap: erase present and absent keys") {
    StlMap<int, int> map;
    map.insert(1, 10);
    map.insert(2, 20);
    CHECK(map.erase(1));
    CHECK_FALSE(map.erase(1));
    CHECK(map.find(1) == nullptr);
    CHECK(map.size() == 1);
    CHECK(map.erase(2));
    CHECK(map.empty());
}

TEST_CASE("StlMap: clear empties the map and it can be reused") {
    StlMap<int, int> map;
    map.insert(1, 10);
    map.insert(2, 20);
    map.clear();

    CHECK(map.empty());
    CHECK(map.size() == 0);
    CHECK(map.find(1) == nullptr);
    CHECK(map.find(2) == nullptr);
    CHECK(map.check_invariants());

    CHECK(map.insert(3, 30));
    REQUIRE(map.find(3) != nullptr);
    CHECK(*map.find(3) == 30);
    CHECK(map.check_invariants());
}

TEST_CASE("StlMap: the pointer from find can change the stored value") {
    StlMap<int, int> map;
    map.insert(1, 10);
    *map.find(1) = 11;
    CHECK(*map.find(1) == 11);
}

TEST_CASE("StlMap: for_each_in_range is inclusive and ascending") {
    StlMap<int, int> map;
    for (int key : {9, 1, 7, 3, 5}) map.insert(key, key * 10);

    auto keys_in = [&](int low, int high) {
        std::vector<int> out;
        map.for_each_in_range(low, high, [&](int key, int) { out.push_back(key); });
        return out;
    };
    CHECK(keys_in(3, 7) == std::vector<int>{3, 5, 7});
    CHECK(keys_in(0, 100) == std::vector<int>{1, 3, 5, 7, 9});
    CHECK(keys_in(5, 5) == std::vector<int>{5});
    CHECK(keys_in(4, 4).empty());                // no key equals 4
    CHECK(keys_in(10, 20).empty());              // above everything
    CHECK(keys_in(-5, 0).empty());               // below everything
    CHECK(keys_in(7, 3).empty());                // low > high
}

TEST_CASE("StlMap: works with a key that only has operator<") {
    StlMap<OnlyLess, int> map;
    map.insert({-600, 1}, 1);
    map.insert({-500, 2}, 2);
    map.insert({-600, 0}, 0);
    std::vector<int> order;
    map.for_each_in_range({-700, 0}, {-400, 1000},
                          [&](const OnlyLess&, int value) { order.push_back(value); });
    CHECK(order == std::vector<int>{0, 1, 2});   // highest threshold first, then older id
}

TEST_CASE("StlMap: counters count allocations and visits") {
    StlMap<int, int>::reset_stats();
    StlMap<int, int> map;
    map.insert(1, 1);
    map.insert(1, 2);                            // duplicate: not an allocation
    map.insert(2, 2);
    map.for_each_in_range(1, 2, [](int, int) {});
    CHECK(StlMap<int, int>::stats().allocations == 2);
    CHECK(StlMap<int, int>::stats().visits == 2);
}

// ---------------------------------------------------------------------------
// StlTrie (the TopicTrie interface)
// ---------------------------------------------------------------------------

TEST_CASE("StlTrie: empty trie") {
    StlTrie<std::vector<int>> trie;
    CHECK(trie.node_count() == 0);
    CHECK(trie.find("news") == nullptr);
    CHECK(trie.check_invariants());
}

TEST_CASE("StlTrie: get_or_create reuses the existing payload") {
    StlTrie<std::vector<int>> trie;
    trie.get_or_create("news").push_back(1);
    trie.get_or_create("news").push_back(2);
    CHECK(trie.node_count() == 1);
    REQUIRE(trie.find("news") != nullptr);
    CHECK(trie.find("news")->size() == 2);
}

TEST_CASE("StlTrie: find never creates") {
    StlTrie<std::vector<int>> trie;
    trie.get_or_create("news/sports");
    CHECK(trie.find("news/x") == nullptr);
    CHECK(trie.find("news/sports/soccer") == nullptr);
    CHECK(trie.node_count() == 1);
}

TEST_CASE("StlTrie: for_each_on_path visits existing prefixes, shortest first") {
    StlTrie<std::vector<int>> trie;
    trie.get_or_create("news").push_back(1);
    trie.get_or_create("news/sports/soccer").push_back(2);   // 'news/sports' stays absent

    std::vector<int> depths;
    trie.for_each_on_path("news/sports/soccer",
                          [&](int depth, std::vector<int>&) { depths.push_back(depth); });
    CHECK(depths == std::vector<int>{1, 3});                 // the depth numbers are kept
}

TEST_CASE("StlTrie: for_each_on_path on a topic with no subscribers visits nothing") {
    StlTrie<std::vector<int>> trie;
    trie.get_or_create("news");
    int visits = 0;
    trie.for_each_on_path("weather/today", [&](int, std::vector<int>&) { ++visits; });
    CHECK(visits == 0);
}

TEST_CASE("StlTrie: for_each_on_path never creates nodes (PUB must not grow the tree)") {
    StlTrie<std::vector<int>> trie;
    trie.get_or_create("news");
    trie.for_each_on_path("news/sports/soccer", [](int, std::vector<int>&) {});
    trie.for_each_on_path("weather", [](int, std::vector<int>&) {});
    CHECK(trie.node_count() == 1);
}

TEST_CASE("StlTrie: a single-segment topic") {
    StlTrie<std::vector<int>> trie;
    trie.get_or_create("news");
    int seen_depth = 0;
    trie.for_each_on_path("news", [&](int depth, std::vector<int>&) { seen_depth = depth; });
    CHECK(seen_depth == 1);
}

TEST_CASE("StlTrie: clear empties the trie and it can be reused") {
    StlTrie<std::vector<int>> trie;
    trie.get_or_create("news").push_back(1);
    trie.get_or_create("news/sports").push_back(2);

    trie.clear();
    CHECK(trie.node_count() == 0);
    CHECK(trie.find("news") == nullptr);
    CHECK(trie.check_invariants());

    trie.get_or_create("weather/today").push_back(3);
    REQUIRE(trie.find("weather/today") != nullptr);
    CHECK(*trie.find("weather/today") == std::vector<int>{3});
    CHECK(trie.node_count() == 1);
    CHECK(trie.check_invariants());
}
