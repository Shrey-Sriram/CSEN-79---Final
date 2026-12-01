
#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "kit/counters.h"

namespace team6 {

template <typename K, typename V>
class AvlTree {
public:
    // Stores a key and all values associated with that key.
    struct Entry {
        K key;
        std::vector<V> values;
    };

private:
    struct Node {
        Entry entry;
        Node* left;
        Node* right;
        int height;

        Node(const K& key, const V& value)
            : entry{key, std::vector<V>{value}},
              left(nullptr),
              right(nullptr),
              height(1) {}
    };

    Node* root_;
    std::size_t size_;
    mutable kit::Counters stats_;

    // Return the height of a node.
    int node_height(const Node* node) const {
        return node == nullptr ? 0 : node->height;
    }

    // Update a node's height.
    void update_height(Node* node) {
        int left_height = node_height(node->left);
        int right_height = node_height(node->right);

        node->height = 1 +
            (left_height > right_height ? left_height : right_height);
    }

    // Return the balance factor of a node.
    int balance_factor(const Node* node) const {
        if (node == nullptr)
            return 0;

        return node_height(node->left) -
               node_height(node->right);
    }

    // Rotate a subtree to the right.
    Node* rotate_right(Node* node) {
        Node* new_root = node->left;
        Node* middle = new_root->right;

        new_root->right = node;
        node->left = middle;

        update_height(node);
        update_height(new_root);

        KIT_COUNT(stats_, moves);

        return new_root;
    }

    // Rotate a subtree to the left.
    Node* rotate_left(Node* node) {
        Node* new_root = node->right;
        Node* middle = new_root->left;

        new_root->left = node;
        node->right = middle;

        update_height(node);
        update_height(new_root);

        KIT_COUNT(stats_, moves);

        return new_root;
    }

    // Restore AVL balance at a node.
    Node* rebalance(Node* node) {
        if (node == nullptr)
            return nullptr;

        update_height(node);

        int balance = balance_factor(node);

        // Left-heavy subtree.
        if (balance > 1) {
            if (balance_factor(node->left) < 0)
                node->left = rotate_left(node->left);

            return rotate_right(node);
        }

        // Right-heavy subtree.
        if (balance < -1) {
            if (balance_factor(node->right) > 0)
                node->right = rotate_right(node->right);

            return rotate_left(node);
        }

        return node;
    }

    // Insert a key-value pair recursively.
    Node* insert_node(Node* node, const K& key, const V& value) {
        if (node == nullptr) {
            Node* new_node = new Node(key, value);
            KIT_COUNT(stats_, allocations);
            return new_node;
        }

        KIT_COUNT(stats_, comparisons);

        if (key < node->entry.key) {
            node->left = insert_node(node->left, key, value);
        } else {
            KIT_COUNT(stats_, comparisons);

            if (node->entry.key < key) {
                node->right = insert_node(node->right, key, value);
            } else {
                // Equal keys share the same node.
                node->entry.values.push_back(value);
                KIT_COUNT(stats_, moves);
                return node;
            }
        }

        return rebalance(node);
    }

    // Find a node with an exact key.
    Node* find_node(const K& key) {
        Node* current = root_;

        while (current != nullptr) {
            KIT_COUNT(stats_, visits);
            KIT_COUNT(stats_, comparisons);

            if (key < current->entry.key) {
                current = current->left;
            } else {
                KIT_COUNT(stats_, comparisons);

                if (current->entry.key < key)
                    current = current->right;
                else
                    return current;
            }
        }

        return nullptr;
    }

    // Const version of find_node.
    const Node* find_node(const K& key) const {
        const Node* current = root_;

        while (current != nullptr) {
            KIT_COUNT(stats_, visits);
            KIT_COUNT(stats_, comparisons);

            if (key < current->entry.key) {
                current = current->left;
            } else {
                KIT_COUNT(stats_, comparisons);

                if (current->entry.key < key)
                    current = current->right;
                else
                    return current;
            }
        }

        return nullptr;
    }

    // Return the node with the smallest key in a subtree.
    const Node* minimum_node(const Node* node) const {
        if (node == nullptr)
            return nullptr;

        while (node->left != nullptr) {
            KIT_COUNT(stats_, visits);
            node = node->left;
        }

        return node;
    }

    // Detach and return the smallest node in a subtree.
    Node* detach_minimum(Node* node, Node*& minimum) {
        if (node->left == nullptr) {
            minimum = node;
            return node->right;
        }

        node->left = detach_minimum(node->left, minimum);

        return rebalance(node);
    }

    // Remove a node whose values vector is empty.
    Node* remove_empty_node(Node* node) {
        if (node->left == nullptr) {
            Node* right = node->right;
            delete node;
            return right;
        }

        if (node->right == nullptr) {
            Node* left = node->left;
            delete node;
            return left;
        }

        Node* minimum = nullptr;
        Node* new_right = detach_minimum(node->right, minimum);

        minimum->left = node->left;
        minimum->right = new_right;

        delete node;

        return rebalance(minimum);
    }

    // Erase one matching value from a node.
    Node* erase_value_node(
        Node* node,
        const K& key,
        const V& value,
        bool& erased
    ) {
        if (node == nullptr)
            return nullptr;

        KIT_COUNT(stats_, comparisons);

        if (key < node->entry.key) {
            node->left = erase_value_node(
                node->left, key, value, erased
            );
        } else {
            KIT_COUNT(stats_, comparisons);

            if (node->entry.key < key) {
                node->right = erase_value_node(
                    node->right, key, value, erased
                );
            } else {
                for (std::size_t i = 0;
                     i < node->entry.values.size(); ++i) {

                    KIT_COUNT(stats_, comparisons);

                    if (node->entry.values[i] == value) {
                        node->entry.values.erase(
                            node->entry.values.begin() + i
                        );

                        erased = true;
                        --size_;

                        KIT_COUNT(stats_, moves);
                        break;
                    }
                }

                // Remove the node only if its values are now empty.
                if (erased && node->entry.values.empty())
                    return remove_empty_node(node);
            }
        }

        return rebalance(node);
    }

    // Erase an entire key and all its values.
    Node* erase_key_node(
        Node* node,
        const K& key,
        bool& erased
    ) {
        if (node == nullptr)
            return nullptr;

        KIT_COUNT(stats_, comparisons);

        if (key < node->entry.key) {
            node->left = erase_key_node(node->left, key, erased);
        } else {
            KIT_COUNT(stats_, comparisons);

            if (node->entry.key < key) {
                node->right = erase_key_node(
                    node->right, key, erased
                );
            } else {
                size_ -= node->entry.values.size();
                erased = true;

                return remove_empty_node(node);
            }
        }

        return rebalance(node);
    }

    // Recursively destroy a subtree.
    void destroy_tree(Node* node) {
        if (node == nullptr)
            return;

        destroy_tree(node->left);
        destroy_tree(node->right);

        delete node;
    }

    // Recursively clone a subtree.
    Node* clone_tree(const Node* source) {
        if (source == nullptr)
            return nullptr;

        Node* copy = new Node(
            source->entry.key,
            source->entry.values[0]
        );

        KIT_COUNT(stats_, allocations);

        try {
            // Copy additional values for this key.
            for (std::size_t i = 1;
                 i < source->entry.values.size(); ++i) {

                copy->entry.values.push_back(
                    source->entry.values[i]
                );
            }

            copy->height = source->height;
            copy->left = clone_tree(source->left);
            copy->right = clone_tree(source->right);
        } catch (...) {
            destroy_tree(copy);
            throw;
        }

        return copy;
    }

    // Check ordering, heights, balance, and count values.
    bool check_node(
        const Node* node,
        const K* minimum,
        const K* maximum,
        std::size_t& count,
        int& calculated_height
    ) const {
        if (node == nullptr) {
            calculated_height = 0;
            return true;
        }

        // Verify binary search tree ordering.
        if (minimum != nullptr && !(*minimum < node->entry.key))
            return false;

        if (maximum != nullptr && !(node->entry.key < *maximum))
            return false;

        if (node->entry.values.empty())
            return false;

        int left_height = 0;
        int right_height = 0;

        if (!check_node(
                node->left,
                minimum,
                &node->entry.key,
                count,
                left_height)) {
            return false;
        }

        if (!check_node(
                node->right,
                &node->entry.key,
                maximum,
                count,
                right_height)) {
            return false;
        }

        int expected_height = 1 +
            (left_height > right_height
                ? left_height
                : right_height);

        if (node->height != expected_height)
            return false;

        int balance = left_height - right_height;

        if (balance < -1 || balance > 1)
            return false;

        count += node->entry.values.size();
        calculated_height = expected_height;

        return true;
    }

public:
    // Iterator visits distinct keys in sorted order.
    class const_iterator {
    private:
        std::vector<const Node*> path_;

        // Add a node and all its left descendants.
        void push_left(const Node* node) {
            while (node != nullptr) {
                path_.push_back(node);
                node = node->left;
            }
        }

        explicit const_iterator(const Node* root) {
            push_left(root);
        }

        explicit const_iterator(
            std::vector<const Node*> path
        )
            : path_(std::move(path)) {}

        friend class AvlTree<K, V>;

    public:
        const_iterator() = default;

        const Entry& operator*() const {
            return path_.back()->entry;
        }

        const Entry* operator->() const {
            return &path_.back()->entry;
        }

        const_iterator& operator++() {
            if (path_.empty())
                return *this;

            const Node* current = path_.back();
            path_.pop_back();

            // The next node may be in the right subtree.
            if (current->right != nullptr)
                push_left(current->right);

            return *this;
        }

        bool operator==(const const_iterator& other) const {
            if (path_.empty() || other.path_.empty())
                return path_.empty() && other.path_.empty();

            return path_.back() == other.path_.back();
        }

        bool operator!=(const const_iterator& other) const {
            return !(*this == other);
        }
    };

    // Default constructor.
    AvlTree()
        : root_(nullptr), size_(0) {}

    // Copy constructor.
    AvlTree(const AvlTree& other)
        : root_(nullptr), size_(other.size_) {

        root_ = clone_tree(other.root_);
    }

    // Copy assignment.
    AvlTree& operator=(const AvlTree& other) {
        if (this != &other) {
            AvlTree temp(other);

            // Include the work performed by the copy.
            stats_ += temp.stats_;

            std::swap(root_, temp.root_);
            std::swap(size_, temp.size_);
        }

        return *this;
    }

    // Move constructor.
    AvlTree(AvlTree&& other)
        : root_(other.root_),
          size_(other.size_),
          stats_(std::move(other.stats_)) {

        other.root_ = nullptr;
        other.size_ = 0;
    }

    // Move assignment.
    AvlTree& operator=(AvlTree&& other) {
        if (this != &other) {
            AvlTree temp(std::move(other));

            std::swap(root_, temp.root_);
            std::swap(size_, temp.size_);

            KIT_COUNT(stats_, moves);
        }

        return *this;
    }

    // Destructor.
    ~AvlTree() {
        clear();
    }

    // Insert a key-value pair.
    // Multiple values can share the same key.
    bool insert(const K& key, const V& value) {
        root_ = insert_node(root_, key, value);
        ++size_;

        return true;
    }

    // Find all values associated with an exact key.
    // Returns nullptr if the key does not exist.
    const std::vector<V>* find(const K& key) const {
        const Node* node = find_node(key);

        if (node == nullptr)
            return nullptr;

        return &node->entry.values;
    }

    // Remove one matching key-value pair.
    bool erase(const K& key, const V& value) {
        bool erased = false;

        root_ = erase_value_node(root_, key, value, erased);

        return erased;
    }

    // Remove a key and all values associated with it.
    bool erase_key(const K& key) {
        bool erased = false;

        root_ = erase_key_node(root_, key, erased);

        return erased;
    }

    // Remove the key and all values stored at it.
    bool erase(const K& key) {
        return erase_key(key);
    }

    // Visit every key-value pair in the inclusive sorted range [low, high].
    template <class Visitor>
    void for_each_in_range(const K& low, const K& high, Visitor visitor) const {
        for (auto it = lower_bound(low); it != end(); ++it) {
            KIT_COUNT(stats_, comparisons);
            if (high < it->key)
                break;

            for (const V& value : it->values) {
                KIT_COUNT(stats_, visits);
                visitor(it->key, value);
            }
        }
    }

    // Find the first key that is not less than the given key.
    const_iterator lower_bound(const K& key) const {
        std::vector<const Node*> path;
        const Node* current = root_;

        while (current != nullptr) {
            KIT_COUNT(stats_, visits);
            KIT_COUNT(stats_, comparisons);

            if (!(current->entry.key < key)) {
                path.push_back(current);
                current = current->left;
            } else {
                current = current->right;
            }
        }

        return const_iterator(std::move(path));
    }

    // Iterator to the smallest key.
    const_iterator begin() const {
        return const_iterator(root_);
    }

    // Iterator representing the end.
    const_iterator end() const {
        return const_iterator();
    }

    // Remove every node.
    void clear() {
        destroy_tree(root_);
        root_ = nullptr;
        size_ = 0;
    }

    bool empty() const {
        return size_ == 0;
    }

    // Bytes in one tree node, for the M5 memory estimate (the values vector's
    // heap storage is counted separately)
    static constexpr std::size_t node_bytes() {
        return sizeof(Node);
    }

    // Number of key-value pairs, including duplicate keys.
    std::size_t size() const {
        return size_;
    }

    // Height of the tree.
    int height() const {
        return node_height(root_);
    }

    const kit::Counters& stats() const {
        return stats_;
    }

    void reset_stats() {
        stats_.reset();
    }

    // Verify all AVL and binary search tree invariants.
    bool check_invariants() const {
        std::size_t count = 0;
        int calculated_height = 0;

        if (!check_node(
                root_,
                nullptr,
                nullptr,
                count,
                calculated_height)) {
            return false;
        }

        return count == size_;
    }
};

}
