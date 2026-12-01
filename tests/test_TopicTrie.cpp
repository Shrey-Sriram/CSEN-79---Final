#include "doctest/doctest.h"
#include "team6/TopicTrie.h"

#include <utility>
#include <vector>

TEST_CASE("TopicTrie: an empty trie") {
    team6::TopicTrie<int> trie;

    REQUIRE(trie.empty());
    REQUIRE(trie.size() == 0);
    REQUIRE(trie.check_invariants());
    REQUIRE(trie.find("news") == nullptr);
}

TEST_CASE("TopicTrie: insertion and exact lookup") {
    team6::TopicTrie<int> trie;

    REQUIRE(trie.insert("news", 100));
    REQUIRE(trie.insert("news/sports", 200));
    REQUIRE(trie.insert("news/sports/soccer", 300));

    REQUIRE(trie.size() == 3);
    REQUIRE(!trie.empty());

    REQUIRE(trie.find("news") != nullptr);
    REQUIRE(trie.find("news/sports") != nullptr);
    REQUIRE(trie.find("news/sports/soccer") != nullptr);

    REQUIRE(trie.find("news") != nullptr);
    REQUIRE(trie.find("news")->size() > 0);
    REQUIRE((*trie.find("news"))[0] == 100);
    REQUIRE(trie.find("news/sports") != nullptr);
    REQUIRE(trie.find("news/sports")->size() > 0);
    REQUIRE((*trie.find("news/sports"))[0] == 200);
    REQUIRE(trie.find("news/sports/soccer") != nullptr);
    REQUIRE(trie.find("news/sports/soccer")->size() > 0);
    REQUIRE((*trie.find("news/sports/soccer"))[0] == 300);

    REQUIRE(trie.find("news/technology") == nullptr);
    REQUIRE(trie.check_invariants());
}

TEST_CASE("TopicTrie: get_or_create reuses topic payloads and visits prefixes") {
    team6::TopicTrie<std::vector<int>> trie;
    trie.get_or_create("news").push_back(1);
    trie.get_or_create("news").push_back(2);
    trie.get_or_create("news/sports/soccer").push_back(3);

    CHECK(trie.size() == 2); // One payload per topic, not per payload element.
    REQUIRE(trie.find("news") != nullptr);
    CHECK(trie.find("news")->size() == 1);
    const std::vector<int> expected_payload{1, 2};
    CHECK(trie.find("news")->front() == expected_payload);
    CHECK(trie.check_invariants());

    std::vector<int> depths;
    trie.for_each_on_path("news/sports/soccer/extra",
        [&](int depth, std::vector<int>& payload) {
            depths.push_back(depth);
            CHECK_FALSE(payload.empty());
        });
    CHECK(depths == std::vector<int>{1, 3});

    const std::size_t old_size = trie.size();
    trie.for_each_on_path("weather/today", [](int, std::vector<int>&) {});
    CHECK(trie.size() == old_size); // Lookup never creates nodes or payloads.
    CHECK(trie.check_invariants());
}

TEST_CASE("TopicTrie: prefix matching") {
    team6::TopicTrie<int> trie;

    trie.insert("news", 100);
    trie.insert("news/sports", 200);
    trie.insert("news/sports/soccer", 300);
    trie.insert("newsletters", 400);

    std::vector<int> results =
        trie.find_prefixes("news/sports/soccer");

    REQUIRE(results.size() == 3);
    REQUIRE(results[0] == 100);
    REQUIRE(results[1] == 200);
    REQUIRE(results[2] == 300);

    // "newsletters" must not match "news".
    std::vector<int> other_results =
        trie.find_prefixes("newsletters");

    REQUIRE(other_results.size() == 1);
    REQUIRE(other_results[0] == 400);

    REQUIRE(trie.check_invariants());
}

TEST_CASE("TopicTrie: duplicate values at the same topic") {
    team6::TopicTrie<int> trie;

    trie.insert("news", 100);
    trie.insert("news", 100);
    trie.insert("news", 200);

    REQUIRE(trie.size() == 3);
    REQUIRE(trie.find("news") != nullptr);
    REQUIRE(trie.find("news")->size() == 3);

    REQUIRE(trie.check_invariants());
}

TEST_CASE("TopicTrie: erasing one value") {
    team6::TopicTrie<int> trie;

    trie.insert("news", 100);
    trie.insert("news", 200);
    trie.insert("news/sports", 300);

    REQUIRE(trie.erase("news", 100));
    REQUIRE(trie.size() == 2);

    REQUIRE(trie.find("news") != nullptr);
    REQUIRE(trie.find("news")->size() == 1);
    REQUIRE(trie.find("news") != nullptr);
    REQUIRE(trie.find("news")->size() > 0);
    REQUIRE((*trie.find("news"))[0] == 200);

    // Value does not exist.
    REQUIRE(!trie.erase("news", 999));

    REQUIRE(trie.check_invariants());
}

TEST_CASE("TopicTrie: erasing an entire topic") {
    team6::TopicTrie<int> trie;

    trie.insert("news", 100);
    trie.insert("news/sports", 200);
    trie.insert("news/sports/soccer", 300);

    REQUIRE(trie.erase_topic("news/sports"));
    REQUIRE(trie.size() == 2);

    // The soccer child should still exist.
    REQUIRE(trie.find("news/sports/soccer") != nullptr);

    // The sports topic itself should have no values.
    REQUIRE(trie.find("news/sports") != nullptr);
    REQUIRE(trie.find("news/sports")->empty());

    REQUIRE(trie.check_invariants());

    REQUIRE(trie.erase_topic("news/sports/soccer"));
    REQUIRE(trie.size() == 1);

    REQUIRE(trie.check_invariants());
}

TEST_CASE("TopicTrie: pruning after erasing the only value") {
    team6::TopicTrie<int> trie;

    trie.insert("news/sports/soccer", 100);

    REQUIRE(trie.erase("news/sports/soccer", 100));
    REQUIRE(trie.empty());

    REQUIRE(trie.find("news") == nullptr);
    REQUIRE(trie.check_invariants());
}

TEST_CASE("TopicTrie: invalid topics") {
    team6::TopicTrie<int> trie;

    REQUIRE(!trie.insert("", 100));
    REQUIRE(!trie.insert("/news", 100));
    REQUIRE(!trie.insert("news/", 100));
    REQUIRE(!trie.insert("news//sports", 100));

    REQUIRE(trie.size() == 0);
    REQUIRE(trie.check_invariants());

    REQUIRE(trie.find_prefixes("/news").empty());
}

TEST_CASE("TopicTrie: clear and reuse") {
    team6::TopicTrie<int> trie;

    trie.insert("news", 100);
    trie.insert("sports", 200);

    trie.clear();

    REQUIRE(trie.empty());
    REQUIRE(trie.size() == 0);
    REQUIRE(trie.check_invariants());

    trie.insert("technology", 300);

    REQUIRE(trie.size() == 1);
    REQUIRE(trie.find("technology") != nullptr);
    REQUIRE(trie.check_invariants());
}

TEST_CASE("TopicTrie: copy constructor") {
    team6::TopicTrie<int> original;

    original.insert("news", 100);
    original.insert("news/sports", 200);

    team6::TopicTrie<int> copied(original);

    REQUIRE(copied.size() == 2);
    REQUIRE(copied.check_invariants());

    // Modifying the original must not affect the copy.
    original.insert("news/technology", 300);

    REQUIRE(original.size() == 3);
    REQUIRE(copied.size() == 2);

    REQUIRE(copied.find("news/technology") == nullptr);
    REQUIRE(copied.check_invariants());
}

TEST_CASE("TopicTrie: copy assignment") {
    team6::TopicTrie<int> original;
    team6::TopicTrie<int> assigned;

    original.insert("news", 100);
    original.insert("sports", 200);

    assigned.insert("old/topic", 999);

    assigned = original;

    REQUIRE(assigned.size() == 2);
    REQUIRE(assigned.find("old/topic") == nullptr);
    REQUIRE(assigned.check_invariants());

    // Modifying original must not affect assigned.
    original.clear();

    REQUIRE(original.empty());
    REQUIRE(assigned.size() == 2);
    REQUIRE(assigned.check_invariants());
}

TEST_CASE("TopicTrie: self-copy assignment") {
    team6::TopicTrie<int> trie;

    trie.insert("news", 100);
    auto& same_object = trie;
    trie = same_object;

    REQUIRE(trie.size() == 1);
    REQUIRE(trie.check_invariants());
}

TEST_CASE("TopicTrie: move constructor") {
    team6::TopicTrie<int> original;

    original.insert("news", 100);
    original.insert("news/sports", 200);

    team6::TopicTrie<int> moved(std::move(original));

    REQUIRE(moved.size() == 2);
    REQUIRE(moved.check_invariants());

    // The original should be empty but still valid.
    REQUIRE(original.empty());
    REQUIRE(original.check_invariants());

    // The moved-from trie should be reusable.
    original.insert("technology", 300);

    REQUIRE(original.size() == 1);
    REQUIRE(original.check_invariants());
}

TEST_CASE("TopicTrie: move assignment") {
    team6::TopicTrie<int> original;
    team6::TopicTrie<int> assigned;

    original.insert("news", 100);
    assigned.insert("old/topic", 999);

    assigned = std::move(original);

    REQUIRE(assigned.size() == 1);
    REQUIRE(assigned.find("news") != nullptr);
    REQUIRE(assigned.find("old/topic") == nullptr);
    REQUIRE(assigned.check_invariants());

    REQUIRE(original.empty());
    REQUIRE(original.check_invariants());
}

TEST_CASE("TopicTrie: self-move assignment") {
    team6::TopicTrie<int> trie;

    trie.insert("news", 100);
    auto& same_object = trie;
    trie = std::move(same_object);

    REQUIRE(trie.size() == 1);
    REQUIRE(trie.check_invariants());
}

TEST_CASE("TopicTrie: statistics") {
    team6::TopicTrie<int> trie;

    trie.insert("news", 100);
    trie.insert("news/sports", 200);

#if KIT_COUNTERS_ENABLED
    REQUIRE(trie.stats().allocations > 0);
#endif

    trie.reset_stats();

    REQUIRE(trie.stats().allocations == 0);
    REQUIRE(trie.stats().comparisons == 0);
    REQUIRE(trie.stats().visits == 0);
    REQUIRE(trie.stats().moves == 0);

    REQUIRE(trie.check_invariants());
}

