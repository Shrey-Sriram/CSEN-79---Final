
#include <cassert>
#include <iostream>
#include <utility>
#include <vector>

#include "../include/team6/AvlTree.h"

int main() {

    // Test an empty tree.
    {
        team6::AvlTree<int, int> tree;

        assert(tree.empty());
        assert(tree.size() == 0);
        assert(tree.height() == 0);
        assert(tree.check_invariants());
        assert(tree.find(10) == nullptr);
    }

    // Test basic insertion and lookup.
    {
        team6::AvlTree<int, int> tree;

        assert(tree.insert(10, 100));
        assert(tree.insert(20, 200));
        assert(tree.insert(30, 300));

        assert(tree.size() == 3);
        assert(tree.find(10) != nullptr);
        assert((*tree.find(10))[0] == 100);
        assert((*tree.find(20))[0] == 200);
        assert((*tree.find(30))[0] == 300);

        assert(tree.find(40) == nullptr);
        assert(tree.check_invariants());
    }

    // Test duplicate keys.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(100, 1);
        tree.insert(100, 2);
        tree.insert(100, 3);

        assert(tree.size() == 3);
        assert(tree.find(100) != nullptr);
        assert(tree.find(100)->size() == 3);

        assert((*tree.find(100))[0] == 1);
        assert((*tree.find(100))[1] == 2);
        assert((*tree.find(100))[2] == 3);

        assert(tree.check_invariants());
    }

    // Test left and right rotations.
    {
        team6::AvlTree<int, int> tree;

        // Right rotation.
        tree.insert(30, 30);
        tree.insert(20, 20);
        tree.insert(10, 10);

        assert(tree.check_invariants());
        assert(tree.height() == 2);

        // Left rotation.
        team6::AvlTree<int, int> tree2;

        tree2.insert(10, 10);
        tree2.insert(20, 20);
        tree2.insert(30, 30);

        assert(tree2.check_invariants());
        assert(tree2.height() == 2);
    }

    // Test double rotations.
    {
        // Left-right rotation.
        team6::AvlTree<int, int> tree;

        tree.insert(30, 30);
        tree.insert(10, 10);
        tree.insert(20, 20);

        assert(tree.check_invariants());
        assert(tree.height() == 2);

        // Right-left rotation.
        team6::AvlTree<int, int> tree2;

        tree2.insert(10, 10);
        tree2.insert(30, 30);
        tree2.insert(20, 20);

        assert(tree2.check_invariants());
        assert(tree2.height() == 2);
    }

    // Test sorted iteration.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(30, 300);
        tree.insert(10, 100);
        tree.insert(20, 200);
        tree.insert(40, 400);

        std::vector<int> keys;

        for (auto it = tree.begin(); it != tree.end(); ++it) {
            keys.push_back(it->key);
        }

        assert(keys.size() == 4);
        assert(keys[0] == 10);
        assert(keys[1] == 20);
        assert(keys[2] == 30);
        assert(keys[3] == 40);

        assert(tree.check_invariants());
    }

    // Test that duplicate keys appear only once in iteration.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(10, 100);
        tree.insert(10, 200);
        tree.insert(20, 300);

        int distinct_keys = 0;

        for (auto it = tree.begin(); it != tree.end(); ++it)
            ++distinct_keys;

        assert(distinct_keys == 2);
        assert(tree.size() == 3);
    }

    // Test lower_bound.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(10, 100);
        tree.insert(20, 200);
        tree.insert(30, 300);
        tree.insert(40, 400);

        auto it = tree.lower_bound(25);

        assert(it != tree.end());
        assert(it->key == 30);

        it = tree.lower_bound(20);

        assert(it != tree.end());
        assert(it->key == 20);

        it = tree.lower_bound(50);

        assert(it == tree.end());

        it = tree.lower_bound(5);

        assert(it != tree.end());
        assert(it->key == 10);
    }

    // Test erasing one value from a duplicate key.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(100, 1);
        tree.insert(100, 2);
        tree.insert(100, 3);

        assert(tree.erase(100, 2));

        assert(tree.size() == 2);
        assert(tree.find(100)->size() == 2);

        assert((*tree.find(100))[0] == 1);
        assert((*tree.find(100))[1] == 3);

        // Value does not exist.
        assert(!tree.erase(100, 999));

        assert(tree.check_invariants());
    }

    // Test removing the last value at a key.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(10, 100);
        tree.insert(20, 200);
        tree.insert(30, 300);

        assert(tree.erase(20, 200));

        assert(tree.find(20) == nullptr);
        assert(tree.size() == 2);
        assert(tree.check_invariants());
    }

    // Test removing an entire key.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(10, 100);
        tree.insert(20, 200);
        tree.insert(20, 201);
        tree.insert(30, 300);

        assert(tree.erase_key(20));

        assert(tree.find(20) == nullptr);
        assert(tree.size() == 2);
        assert(tree.check_invariants());

        assert(!tree.erase_key(999));
    }

    // Test deleting the root and nodes with two children.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(20, 20);
        tree.insert(10, 10);
        tree.insert(30, 30);
        tree.insert(5, 5);
        tree.insert(15, 15);
        tree.insert(25, 25);
        tree.insert(35, 35);

        assert(tree.erase_key(20));

        assert(tree.find(20) == nullptr);
        assert(tree.size() == 6);
        assert(tree.check_invariants());
    }

    // Test repeated insertions and deletions.
    {
        team6::AvlTree<int, int> tree;

        for (int i = 0; i < 100; ++i)
            tree.insert(i, i * 10);

        assert(tree.size() == 100);
        assert(tree.check_invariants());

        for (int i = 0; i < 100; i += 2)
            assert(tree.erase_key(i));

        assert(tree.size() == 50);
        assert(tree.check_invariants());

        for (int i = 1; i < 100; i += 2)
            assert(tree.erase_key(i));

        assert(tree.empty());
        assert(tree.height() == 0);
        assert(tree.check_invariants());
    }

    // Test copy constructor.
    {
        team6::AvlTree<int, int> original;

        original.insert(10, 100);
        original.insert(20, 200);
        original.insert(20, 201);

        team6::AvlTree<int, int> copied(original);

        assert(copied.size() == 3);
        assert(copied.check_invariants());

        original.insert(30, 300);

        assert(original.size() == 4);
        assert(copied.size() == 3);

        assert(copied.find(30) == nullptr);
        assert(copied.check_invariants());
    }

    // Test copy assignment.
    {
        team6::AvlTree<int, int> original;
        team6::AvlTree<int, int> assigned;

        original.insert(10, 100);
        original.insert(20, 200);

        assigned.insert(99, 999);

        assigned = original;

        assert(assigned.size() == 2);
        assert(assigned.find(99) == nullptr);
        assert(assigned.check_invariants());

        original.clear();

        assert(original.empty());
        assert(assigned.size() == 2);
        assert(assigned.check_invariants());
    }

    // Test self-copy assignment.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(10, 100);
        tree = tree;

        assert(tree.size() == 1);
        assert(tree.check_invariants());
    }

    // Test move constructor.
    {
        team6::AvlTree<int, int> original;

        original.insert(10, 100);
        original.insert(20, 200);

        team6::AvlTree<int, int> moved(std::move(original));

        assert(moved.size() == 2);
        assert(moved.check_invariants());

        assert(original.empty());
        assert(original.check_invariants());

        // Moved-from tree should be reusable.
        original.insert(30, 300);

        assert(original.size() == 1);
        assert(original.check_invariants());
    }

    // Test move assignment.
    {
        team6::AvlTree<int, int> original;
        team6::AvlTree<int, int> assigned;

        original.insert(10, 100);
        assigned.insert(99, 999);

        assigned = std::move(original);

        assert(assigned.size() == 1);
        assert(assigned.find(10) != nullptr);
        assert(assigned.find(99) == nullptr);
        assert(assigned.check_invariants());

        assert(original.empty());
        assert(original.check_invariants());
    }

    // Test self-move assignment.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(10, 100);
        tree = std::move(tree);

        assert(tree.size() == 1);
        assert(tree.check_invariants());
    }

    // Test clear and reuse.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(10, 100);
        tree.insert(20, 200);

        tree.clear();

        assert(tree.empty());
        assert(tree.height() == 0);
        assert(tree.check_invariants());

        tree.insert(30, 300);

        assert(tree.size() == 1);
        assert(tree.check_invariants());
    }

    // Test statistics.
    {
        team6::AvlTree<int, int> tree;

        tree.insert(10, 100);
        tree.insert(20, 200);
        tree.insert(30, 300);

        assert(tree.stats().allocations > 0);
        assert(tree.stats().comparisons > 0);

        tree.reset_stats();

        assert(tree.stats().allocations == 0);
        assert(tree.stats().comparisons == 0);
        assert(tree.stats().visits == 0);
        assert(tree.stats().moves == 0);

        assert(tree.check_invariants());
    }

    std::cout << "All AvlTree tests passed!" << std::endl;

    return 0;
}
