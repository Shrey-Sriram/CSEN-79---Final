
#include <cassert>
#include <iostream>
#include <utility>
#include <vector>

#include "../include/team6/TopicTrie.h"

int main() {
    // Test an empty trie.
    {
        team6::TopicTrie<int> trie;

        assert(trie.empty());
        assert(trie.size() == 0);
        assert(trie.check_invariants());
        assert(trie.find("news") == nullptr);
    }

    // Test insertion and exact lookup.
    {
        team6::TopicTrie<int> trie;

        assert(trie.insert("news", 100));
        assert(trie.insert("news/sports", 200));
        assert(trie.insert("news/sports/soccer", 300));

        assert(trie.size() == 3);
        assert(!trie.empty());

        assert(trie.find("news") != nullptr);
        assert(trie.find("news/sports") != nullptr);
        assert(trie.find("news/sports/soccer") != nullptr);

        assert((*trie.find("news"))[0] == 100);
        assert((*trie.find("news/sports"))[0] == 200);
        assert((*trie.find("news/sports/soccer"))[0] == 300);

        assert(trie.find("news/technology") == nullptr);
        assert(trie.check_invariants());
    }

    // Test prefix matching.
    {
        team6::TopicTrie<int> trie;

        trie.insert("news", 100);
        trie.insert("news/sports", 200);
        trie.insert("news/sports/soccer", 300);
        trie.insert("newsletters", 400);

        std::vector<int> results =
            trie.find_prefixes("news/sports/soccer");

        assert(results.size() == 3);
        assert(results[0] == 100);
        assert(results[1] == 200);
        assert(results[2] == 300);

        // "newsletters" must not match "news".
        std::vector<int> other_results =
            trie.find_prefixes("newsletters");

        assert(other_results.size() == 1);
        assert(other_results[0] == 400);

        assert(trie.check_invariants());
    }

    // Test duplicate values at the same topic.
    {
        team6::TopicTrie<int> trie;

        trie.insert("news", 100);
        trie.insert("news", 100);
        trie.insert("news", 200);

        assert(trie.size() == 3);
        assert(trie.find("news")->size() == 3);

        assert(trie.check_invariants());
    }

    // Test erasing one value.
    {
        team6::TopicTrie<int> trie;

        trie.insert("news", 100);
        trie.insert("news", 200);
        trie.insert("news/sports", 300);

        assert(trie.erase("news", 100));
        assert(trie.size() == 2);

        assert(trie.find("news")->size() == 1);
        assert((*trie.find("news"))[0] == 200);

        // Value does not exist.
        assert(!trie.erase("news", 999));

        assert(trie.check_invariants());
    }

    // Test erasing an entire topic.
    {
        team6::TopicTrie<int> trie;

        trie.insert("news", 100);
        trie.insert("news/sports", 200);
        trie.insert("news/sports/soccer", 300);

        assert(trie.erase_topic("news/sports"));
        assert(trie.size() == 2);

        // The soccer child should still exist.
        assert(trie.find("news/sports/soccer") != nullptr);

        // The sports topic itself should have no values.
        assert(trie.find("news/sports")->empty());

        assert(trie.check_invariants());

        assert(trie.erase_topic("news/sports/soccer"));
        assert(trie.size() == 1);

        assert(trie.check_invariants());
    }

    // Test pruning after erasing the only value.
    {
        team6::TopicTrie<int> trie;

        trie.insert("news/sports/soccer", 100);

        assert(trie.erase("news/sports/soccer", 100));
        assert(trie.empty());

        assert(trie.find("news") == nullptr);
        assert(trie.check_invariants());
    }

    // Test invalid topics.
    {
        team6::TopicTrie<int> trie;

        assert(!trie.insert("", 100));
        assert(!trie.insert("/news", 100));
        assert(!trie.insert("news/", 100));
        assert(!trie.insert("news//sports", 100));

        assert(trie.size() == 0);
        assert(trie.check_invariants());

        assert(trie.find_prefixes("/news").empty());
    }

    // Test clear and reuse.
    {
        team6::TopicTrie<int> trie;

        trie.insert("news", 100);
        trie.insert("sports", 200);

        trie.clear();

        assert(trie.empty());
        assert(trie.size() == 0);
        assert(trie.check_invariants());

        trie.insert("technology", 300);

        assert(trie.size() == 1);
        assert(trie.find("technology") != nullptr);
        assert(trie.check_invariants());
    }

    // Test copy constructor.
    {
        team6::TopicTrie<int> original;

        original.insert("news", 100);
        original.insert("news/sports", 200);

        team6::TopicTrie<int> copied(original);

        assert(copied.size() == 2);
        assert(copied.check_invariants());

        // Modifying the original must not affect the copy.
        original.insert("news/technology", 300);

        assert(original.size() == 3);
        assert(copied.size() == 2);

        assert(copied.find("news/technology") == nullptr);
        assert(copied.check_invariants());
    }

    // Test copy assignment.
    {
        team6::TopicTrie<int> original;
        team6::TopicTrie<int> assigned;

        original.insert("news", 100);
        original.insert("sports", 200);

        assigned.insert("old/topic", 999);

        assigned = original;

        assert(assigned.size() == 2);
        assert(assigned.find("old/topic") == nullptr);
        assert(assigned.check_invariants());

        // Modifying original must not affect assigned.
        original.clear();

        assert(original.empty());
        assert(assigned.size() == 2);
        assert(assigned.check_invariants());
    }

    // Test self-copy assignment.
    {
        team6::TopicTrie<int> trie;

        trie.insert("news", 100);
        trie = trie;

        assert(trie.size() == 1);
        assert(trie.check_invariants());
    }

    // Test move constructor.
    {
        team6::TopicTrie<int> original;

        original.insert("news", 100);
        original.insert("news/sports", 200);

        team6::TopicTrie<int> moved(std::move(original));

        assert(moved.size() == 2);
        assert(moved.check_invariants());

        // The original should be empty but still valid.
        assert(original.empty());
        assert(original.check_invariants());

        // The moved-from trie should be reusable.
        original.insert("technology", 300);

        assert(original.size() == 1);
        assert(original.check_invariants());
    }

    // Test move assignment.
    {
        team6::TopicTrie<int> original;
        team6::TopicTrie<int> assigned;

        original.insert("news", 100);
        assigned.insert("old/topic", 999);

        assigned = std::move(original);

        assert(assigned.size() == 1);
        assert(assigned.find("news") != nullptr);
        assert(assigned.find("old/topic") == nullptr);
        assert(assigned.check_invariants());

        assert(original.empty());
        assert(original.check_invariants());
    }

    // Test self-move assignment.
    {
        team6::TopicTrie<int> trie;

        trie.insert("news", 100);
        trie = std::move(trie);

        assert(trie.size() == 1);
        assert(trie.check_invariants());
    }

    // Test statistics.
    {
        team6::TopicTrie<int> trie;

        trie.insert("news", 100);
        trie.insert("news/sports", 200);

        assert(trie.stats().allocations > 0);

        trie.reset_stats();

        assert(trie.stats().allocations == 0);
        assert(trie.stats().comparisons == 0);
        assert(trie.stats().visits == 0);
        assert(trie.stats().moves == 0);

        assert(trie.check_invariants());
    }

    std::cout << "All TopicTrie tests passed!" << std::endl;

    return 0;
}
