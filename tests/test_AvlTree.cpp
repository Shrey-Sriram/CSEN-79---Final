#include "doctest/doctest.h"
#include "team6/AvlTree.h"

#include <utility>
#include <vector>

TEST_CASE("AvlTree: an empty tree") {
    team6::AvlTree<int, int> tree;

    REQUIRE(tree.empty());
    REQUIRE(tree.size() == 0);
    REQUIRE(tree.height() == 0);
    REQUIRE(tree.check_invariants());
    REQUIRE(tree.find(10) == nullptr);
}

TEST_CASE("AvlTree: basic insertion and lookup") {
    team6::AvlTree<int, int> tree;

    REQUIRE(tree.insert(10, 100));
    REQUIRE(tree.insert(20, 200));
    REQUIRE(tree.insert(30, 300));

    REQUIRE(tree.size() == 3);
    REQUIRE(tree.find(10) != nullptr);
    REQUIRE(tree.find(10) != nullptr);
    REQUIRE(tree.find(10)->size() > 0);
    REQUIRE((*tree.find(10))[0] == 100);
    REQUIRE(tree.find(20) != nullptr);
    REQUIRE(tree.find(20)->size() > 0);
    REQUIRE((*tree.find(20))[0] == 200);
    REQUIRE(tree.find(30) != nullptr);
    REQUIRE(tree.find(30)->size() > 0);
    REQUIRE((*tree.find(30))[0] == 300);

    REQUIRE(tree.find(40) == nullptr);
    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: duplicate keys") {
    team6::AvlTree<int, int> tree;

    tree.insert(100, 1);
    tree.insert(100, 2);
    tree.insert(100, 3);

    REQUIRE(tree.size() == 3);
    REQUIRE(tree.find(100) != nullptr);
    REQUIRE(tree.find(100) != nullptr);
    REQUIRE(tree.find(100)->size() == 3);

    REQUIRE(tree.find(100) != nullptr);
    REQUIRE(tree.find(100)->size() > 0);
    REQUIRE((*tree.find(100))[0] == 1);
    REQUIRE(tree.find(100) != nullptr);
    REQUIRE(tree.find(100)->size() > 1);
    REQUIRE((*tree.find(100))[1] == 2);
    REQUIRE(tree.find(100) != nullptr);
    REQUIRE(tree.find(100)->size() > 2);
    REQUIRE((*tree.find(100))[2] == 3);

    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: left and right rotations") {
    team6::AvlTree<int, int> tree;

    // Right rotation.
    tree.insert(30, 30);
    tree.insert(20, 20);
    tree.insert(10, 10);

    REQUIRE(tree.check_invariants());
    REQUIRE(tree.height() == 2);

    // Left rotation.
    team6::AvlTree<int, int> tree2;

    tree2.insert(10, 10);
    tree2.insert(20, 20);
    tree2.insert(30, 30);

    REQUIRE(tree2.check_invariants());
    REQUIRE(tree2.height() == 2);
}

TEST_CASE("AvlTree: double rotations") {
    // Left-right rotation.
    team6::AvlTree<int, int> tree;

    tree.insert(30, 30);
    tree.insert(10, 10);
    tree.insert(20, 20);

    REQUIRE(tree.check_invariants());
    REQUIRE(tree.height() == 2);

    // Right-left rotation.
    team6::AvlTree<int, int> tree2;

    tree2.insert(10, 10);
    tree2.insert(30, 30);
    tree2.insert(20, 20);

    REQUIRE(tree2.check_invariants());
    REQUIRE(tree2.height() == 2);
}

TEST_CASE("AvlTree: sorted iteration") {
    team6::AvlTree<int, int> tree;

    tree.insert(30, 300);
    tree.insert(10, 100);
    tree.insert(20, 200);
    tree.insert(40, 400);

    std::vector<int> keys;

    for (auto it = tree.begin(); it != tree.end(); ++it) {
        keys.push_back(it->key);
    }

    REQUIRE(keys.size() == 4);
    REQUIRE(keys[0] == 10);
    REQUIRE(keys[1] == 20);
    REQUIRE(keys[2] == 30);
    REQUIRE(keys[3] == 40);

    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: that duplicate keys appear only once in iteration") {
    team6::AvlTree<int, int> tree;

    tree.insert(10, 100);
    tree.insert(10, 200);
    tree.insert(20, 300);

    int distinct_keys = 0;

    for (auto it = tree.begin(); it != tree.end(); ++it)
        ++distinct_keys;

    REQUIRE(distinct_keys == 2);
    REQUIRE(tree.size() == 3);
}

TEST_CASE("AvlTree: lower_bound") {
    team6::AvlTree<int, int> tree;

    tree.insert(10, 100);
    tree.insert(20, 200);
    tree.insert(30, 300);
    tree.insert(40, 400);

    auto it = tree.lower_bound(25);

    REQUIRE(it != tree.end());
    REQUIRE(it->key == 30);

    it = tree.lower_bound(20);

    REQUIRE(it != tree.end());
    REQUIRE(it->key == 20);

    it = tree.lower_bound(50);

    REQUIRE(it == tree.end());

    it = tree.lower_bound(5);

    REQUIRE(it != tree.end());
    REQUIRE(it->key == 10);
}

TEST_CASE("AvlTree: inclusive range traversal and erase by key") {
    team6::AvlTree<int, int> tree;
    tree.insert(1, 10);
    tree.insert(2, 20);
    tree.insert(2, 21);
    tree.insert(3, 30);
    tree.insert(4, 40);

    std::vector<std::pair<int, int>> values;
    tree.for_each_in_range(2, 3, [&](int key, int value) {
        values.emplace_back(key, value);
    });
    const std::vector<std::pair<int, int>> expected{{2, 20}, {2, 21}, {3, 30}};
    CHECK(values == expected);

    values.clear();
    tree.for_each_in_range(5, 7, [&](int key, int value) {
        values.emplace_back(key, value);
    });
    CHECK(values.empty());

    CHECK(tree.erase(2));
    CHECK_FALSE(tree.erase(2));
    CHECK(tree.find(2) == nullptr);
    CHECK(tree.size() == 3);
    CHECK(tree.check_invariants());
}

TEST_CASE("AvlTree: erasing one value from a duplicate key") {
    team6::AvlTree<int, int> tree;

    tree.insert(100, 1);
    tree.insert(100, 2);
    tree.insert(100, 3);

    REQUIRE(tree.erase(100, 2));

    REQUIRE(tree.size() == 2);
    REQUIRE(tree.find(100) != nullptr);
    REQUIRE(tree.find(100)->size() == 2);

    REQUIRE(tree.find(100) != nullptr);
    REQUIRE(tree.find(100)->size() > 0);
    REQUIRE((*tree.find(100))[0] == 1);
    REQUIRE(tree.find(100) != nullptr);
    REQUIRE(tree.find(100)->size() > 1);
    REQUIRE((*tree.find(100))[1] == 3);

    // Value does not exist.
    REQUIRE(!tree.erase(100, 999));

    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: removing the last value at a key") {
    team6::AvlTree<int, int> tree;

    tree.insert(10, 100);
    tree.insert(20, 200);
    tree.insert(30, 300);

    REQUIRE(tree.erase(20, 200));

    REQUIRE(tree.find(20) == nullptr);
    REQUIRE(tree.size() == 2);
    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: removing an entire key") {
    team6::AvlTree<int, int> tree;

    tree.insert(10, 100);
    tree.insert(20, 200);
    tree.insert(20, 201);
    tree.insert(30, 300);

    REQUIRE(tree.erase_key(20));

    REQUIRE(tree.find(20) == nullptr);
    REQUIRE(tree.size() == 2);
    REQUIRE(tree.check_invariants());

    REQUIRE(!tree.erase_key(999));
}

TEST_CASE("AvlTree: deleting the root and nodes with two children") {
    team6::AvlTree<int, int> tree;

    tree.insert(20, 20);
    tree.insert(10, 10);
    tree.insert(30, 30);
    tree.insert(5, 5);
    tree.insert(15, 15);
    tree.insert(25, 25);
    tree.insert(35, 35);

    REQUIRE(tree.erase_key(20));

    REQUIRE(tree.find(20) == nullptr);
    REQUIRE(tree.size() == 6);
    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: repeated insertions and deletions") {
    team6::AvlTree<int, int> tree;

    for (int i = 0; i < 100; ++i)
        tree.insert(i, i * 10);

    REQUIRE(tree.size() == 100);
    REQUIRE(tree.check_invariants());

    for (int i = 0; i < 100; i += 2)
        REQUIRE(tree.erase_key(i));

    REQUIRE(tree.size() == 50);
    REQUIRE(tree.check_invariants());

    for (int i = 1; i < 100; i += 2)
        REQUIRE(tree.erase_key(i));

    REQUIRE(tree.empty());
    REQUIRE(tree.height() == 0);
    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: copy constructor") {
    team6::AvlTree<int, int> original;

    original.insert(10, 100);
    original.insert(20, 200);
    original.insert(20, 201);

    team6::AvlTree<int, int> copied(original);

    REQUIRE(copied.size() == 3);
    REQUIRE(copied.check_invariants());

    original.insert(30, 300);

    REQUIRE(original.size() == 4);
    REQUIRE(copied.size() == 3);

    REQUIRE(copied.find(30) == nullptr);
    REQUIRE(copied.check_invariants());
}

TEST_CASE("AvlTree: copy assignment") {
    team6::AvlTree<int, int> original;
    team6::AvlTree<int, int> assigned;

    original.insert(10, 100);
    original.insert(20, 200);

    assigned.insert(99, 999);

    assigned = original;

    REQUIRE(assigned.size() == 2);
    REQUIRE(assigned.find(99) == nullptr);
    REQUIRE(assigned.check_invariants());

    original.clear();

    REQUIRE(original.empty());
    REQUIRE(assigned.size() == 2);
    REQUIRE(assigned.check_invariants());
}

TEST_CASE("AvlTree: self-copy assignment") {
    team6::AvlTree<int, int> tree;

    tree.insert(10, 100);
    auto& same_object = tree;
    tree = same_object;

    REQUIRE(tree.size() == 1);
    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: move constructor") {
    team6::AvlTree<int, int> original;

    original.insert(10, 100);
    original.insert(20, 200);

    team6::AvlTree<int, int> moved(std::move(original));

    REQUIRE(moved.size() == 2);
    REQUIRE(moved.check_invariants());

    REQUIRE(original.empty());
    REQUIRE(original.check_invariants());

    // Moved-from tree should be reusable.
    original.insert(30, 300);

    REQUIRE(original.size() == 1);
    REQUIRE(original.check_invariants());
}

TEST_CASE("AvlTree: move assignment") {
    team6::AvlTree<int, int> original;
    team6::AvlTree<int, int> assigned;

    original.insert(10, 100);
    assigned.insert(99, 999);

    assigned = std::move(original);

    REQUIRE(assigned.size() == 1);
    REQUIRE(assigned.find(10) != nullptr);
    REQUIRE(assigned.find(99) == nullptr);
    REQUIRE(assigned.check_invariants());

    REQUIRE(original.empty());
    REQUIRE(original.check_invariants());
}

TEST_CASE("AvlTree: self-move assignment") {
    team6::AvlTree<int, int> tree;

    tree.insert(10, 100);
    auto& same_object = tree;
    tree = std::move(same_object);

    REQUIRE(tree.size() == 1);
    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: clear and reuse") {
    team6::AvlTree<int, int> tree;

    tree.insert(10, 100);
    tree.insert(20, 200);

    tree.clear();

    REQUIRE(tree.empty());
    REQUIRE(tree.height() == 0);
    REQUIRE(tree.check_invariants());

    tree.insert(30, 300);

    REQUIRE(tree.size() == 1);
    REQUIRE(tree.check_invariants());
}

TEST_CASE("AvlTree: statistics") {
    team6::AvlTree<int, int> tree;

    tree.insert(10, 100);
    tree.insert(20, 200);
    tree.insert(30, 300);

#if KIT_COUNTERS_ENABLED
    REQUIRE(tree.stats().allocations > 0);
#endif
#if KIT_COUNTERS_ENABLED
    REQUIRE(tree.stats().comparisons > 0);
#endif

    tree.reset_stats();

    REQUIRE(tree.stats().allocations == 0);
    REQUIRE(tree.stats().comparisons == 0);
    REQUIRE(tree.stats().visits == 0);
    REQUIRE(tree.stats().moves == 0);

    REQUIRE(tree.check_invariants());
}

