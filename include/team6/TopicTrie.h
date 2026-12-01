
#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "kit/counters.h"

namespace team6 {

template <typename T>
class TopicTrie {
private:
    struct Node {
        std::string segment;
        Node* parent;
        Node* first_child;
        Node* next_sibling;
        std::vector<T> values;

        Node(const std::string& name, Node* parent_node)
            : segment(name),
              parent(parent_node),
              first_child(nullptr),
              next_sibling(nullptr) {}
    };

    Node* root_;
    std::size_t size_;
    mutable kit::Counters stats_;

    // Find a child with the given segment.
    Node* find_child(Node* parent, const std::string& segment) {
        Node* current = parent->first_child;

        while (current != nullptr) {
            KIT_COUNT(stats_, visits);
            KIT_COUNT(stats_, comparisons);

            if (current->segment == segment)
                return current;

            current = current->next_sibling;
        }

        return nullptr;
    }

    // Const version of find_child.
    const Node* find_child(
        const Node* parent,
        const std::string& segment
    ) const {
        const Node* current = parent->first_child;

        while (current != nullptr) {
            KIT_COUNT(stats_, visits);
            KIT_COUNT(stats_, comparisons);

            if (current->segment == segment)
                return current;

            current = current->next_sibling;
        }

        return nullptr;
    }

    // Check that the topic has no empty segments.
    bool valid_topic(const std::string& topic) const {
        if (topic.empty() ||
            topic.front() == '/' ||
            topic.back() == '/') {
            return false;
        }

        return topic.find("//") == std::string::npos;
    }

    // Find the node representing the complete topic.
    Node* find_node(const std::string& topic) {
        if (!valid_topic(topic))
            return nullptr;

        Node* current = root_;
        std::size_t start = 0;

        while (start < topic.size()) {
            std::size_t end = topic.find('/', start);

            if (end == std::string::npos)
                end = topic.size();

            std::string segment = topic.substr(start, end - start);

            current = find_child(current, segment);

            if (current == nullptr)
                return nullptr;

            start = end + 1;
        }

        return current;
    }

    // Const version of find_node.
    const Node* find_node(const std::string& topic) const {
        if (!valid_topic(topic))
            return nullptr;

        const Node* current = root_;
        std::size_t start = 0;

        while (start < topic.size()) {
            std::size_t end = topic.find('/', start);

            if (end == std::string::npos)
                end = topic.size();

            std::string segment = topic.substr(start, end - start);

            current = find_child(current, segment);

            if (current == nullptr)
                return nullptr;

            start = end + 1;
        }

        return current;
    }

    // Remove a node from its parent's child list.
    void unlink_node(Node* node) {
        Node* parent = node->parent;

        if (parent->first_child == node) {
            parent->first_child = node->next_sibling;
        } else {
            Node* current = parent->first_child;

            while (current != nullptr &&
                   current->next_sibling != node) {
                current = current->next_sibling;
            }

            if (current != nullptr)
                current->next_sibling = node->next_sibling;
        }

        delete node;
    }

    // Remove empty nodes going back toward the root.
    void prune(Node* node) {
        while (node != root_ &&
               node->values.empty() &&
               node->first_child == nullptr) {

            Node* parent = node->parent;
            unlink_node(node);
            node = parent;
        }
    }

    // Recursively destroy all children of a node.
    void destroy_children(Node* node) {
        Node* child = node->first_child;

        while (child != nullptr) {
            Node* next = child->next_sibling;

            destroy_children(child);
            delete child;

            child = next;
        }

        node->first_child = nullptr;
    }

    // Create a deep copy of a node and its descendants.
    Node* clone_subtree(const Node* source, Node* parent) {
        Node* copy = new Node(source->segment, parent);
        KIT_COUNT(stats_, allocations);

        try {
            copy->values = source->values;

            Node* previous = nullptr;
            const Node* child = source->first_child;

            while (child != nullptr) {
                Node* child_copy = clone_subtree(child, copy);

                if (previous == nullptr) {
                    copy->first_child = child_copy;
                } else {
                    previous->next_sibling = child_copy;
                }

                previous = child_copy;
                child = child->next_sibling;
            }
        } catch (...) {
            destroy_children(copy);
            delete copy;
            throw;
        }

        return copy;
    }

    // Check the structure and count stored values.
    bool check_node(const Node* node, std::size_t& count) const {
        const Node* child = node->first_child;

        while (child != nullptr) {
            if (child->parent != node || child->segment.empty())
                return false;

            // Sibling segments must be unique.
            const Node* other = child->next_sibling;

            while (other != nullptr) {
                if (other->segment == child->segment)
                    return false;

                other = other->next_sibling;
            }

            count += child->values.size();

            if (!check_node(child, count))
                return false;

            child = child->next_sibling;
        }

        return true;
    }

public:
    // Default constructor.
    TopicTrie()
        : root_(new Node("", nullptr)), size_(0) {
        KIT_COUNT(stats_, allocations);
    }

    // Copy constructor: creates an independent copy.
    TopicTrie(const TopicTrie& other)
        : root_(new Node("", nullptr)), size_(other.size_) {

        KIT_COUNT(stats_, allocations);

        try {
            Node* previous = nullptr;
            const Node* child = other.root_->first_child;

            while (child != nullptr) {
                Node* child_copy = clone_subtree(child, root_);

                if (previous == nullptr) {
                    root_->first_child = child_copy;
                } else {
                    previous->next_sibling = child_copy;
                }

                previous = child_copy;
                child = child->next_sibling;
            }
        } catch (...) {
            destroy_children(root_);
            delete root_;
            throw;
        }
    }

    // Copy assignment: replaces this trie with an independent copy.
    TopicTrie& operator=(const TopicTrie& other) {
        if (this != &other) {
            TopicTrie temp(other);

            // Include the allocations performed by the copy.
            stats_ += temp.stats_;

            std::swap(root_, temp.root_);
            std::swap(size_, temp.size_);
        }

        return *this;
    }

    // Move constructor: transfers ownership of the nodes.
    TopicTrie(TopicTrie&& other)
        : root_(new Node("", nullptr)), size_(0) {

        // The new root becomes the moved-from trie's empty root.
        KIT_COUNT(other.stats_, allocations);

        std::swap(root_, other.root_);
        std::swap(size_, other.size_);

        KIT_COUNT(stats_, moves);
    }

    // Move assignment: transfers ownership and frees old nodes.
    TopicTrie& operator=(TopicTrie&& other) {
        if (this != &other) {
            TopicTrie temp(std::move(other));

            std::swap(root_, temp.root_);
            std::swap(size_, temp.size_);

            KIT_COUNT(stats_, moves);
        }

        return *this;
    }

    // Destructor.
    ~TopicTrie() {
        clear();
        delete root_;
    }

    // Return the payload for an exact topic, creating the topic path and
    // one default payload if necessary.
    T& get_or_create(const std::string& topic) {
        if (!valid_topic(topic))
            throw std::invalid_argument("invalid topic");

        Node* current = root_;
        std::size_t start = 0;
        while (start < topic.size()) {
            std::size_t end = topic.find('/', start);
            if (end == std::string::npos)
                end = topic.size();

            const std::string segment = topic.substr(start, end - start);
            Node* child = find_child(current, segment);
            if (child == nullptr) {
                child = new Node(segment, current);
                KIT_COUNT(stats_, allocations);
                child->next_sibling = current->first_child;
                current->first_child = child;
            }

            current = child;
            start = end + 1;
        }

        if (current->values.empty()) {
            current->values.emplace_back();
            ++size_;
            KIT_COUNT(stats_, allocations);
        }
        return current->values.front();
    }

    // Visit existing topic prefixes from shortest to longest. This is
    // read-only with respect to the trie: missing nodes are never created.
    template <class Visitor>
    void for_each_on_path(const std::string& topic, Visitor visitor) {
        if (!valid_topic(topic))
            return;

        Node* current = root_;
        std::size_t start = 0;
        int depth = 0;
        while (start < topic.size()) {
            std::size_t end = topic.find('/', start);
            if (end == std::string::npos)
                end = topic.size();

            const std::string segment = topic.substr(start, end - start);
            current = find_child(current, segment);
            if (current == nullptr)
                return;

            ++depth;
            if (!current->values.empty()) {
                KIT_COUNT(stats_, visits);
                visitor(depth, current->values.front());
            }
            start = end + 1;
        }
    }

    // Visit all stored payload values without changing operation counters.
    // This is useful for collecting per-payload statistics.
    template <class Visitor>
    void for_each_payload(Visitor visitor) const {
        auto walk = [&](auto&& self, const Node* node) -> void {
            for (const Node* child = node->first_child;
                 child != nullptr;
                 child = child->next_sibling) {
                for (const T& value : child->values)
                    visitor(value);
                self(self, child);
            }
        };
        walk(walk, root_);
    }

    // Insert a value at an exact topic.
    bool insert(const std::string& topic, const T& value) {
        if (!valid_topic(topic))
            return false;

        Node* current = root_;
        std::size_t start = 0;

        while (start < topic.size()) {
            std::size_t end = topic.find('/', start);

            if (end == std::string::npos)
                end = topic.size();

            std::string segment = topic.substr(start, end - start);

            Node* child = find_child(current, segment);

            if (child == nullptr) {
                child = new Node(segment, current);
                KIT_COUNT(stats_, allocations);

                child->next_sibling = current->first_child;
                current->first_child = child;
            }

            current = child;
            start = end + 1;
        }

        current->values.push_back(value);
        ++size_;

        KIT_COUNT(stats_, moves);

        return true;
    }

    // Const version of find.
    const std::vector<T>* find(const std::string& topic) const {
        const Node* node = find_node(topic);

        if (node == nullptr)
            return nullptr;

        return &node->values;
    }

    // Collect values stored at the topic and all its parent topics.
    std::vector<T> find_prefixes(const std::string& topic) const {
        std::vector<T> result;

        if (!valid_topic(topic))
            return result;

        const Node* current = root_;
        std::size_t start = 0;

        while (start < topic.size()) {
            std::size_t end = topic.find('/', start);

            if (end == std::string::npos)
                end = topic.size();

            std::string segment = topic.substr(start, end - start);

            current = find_child(current, segment);

            if (current == nullptr)
                break;

            for (const T& value : current->values) {
                result.push_back(value);
                KIT_COUNT(stats_, visits);
            }

            start = end + 1;
        }

        return result;
    }

    // Remove one matching value from an exact topic.
    bool erase(const std::string& topic, const T& value) {
        Node* node = find_node(topic);

        if (node == nullptr)
            return false;

        for (std::size_t i = 0; i < node->values.size(); ++i) {
            KIT_COUNT(stats_, comparisons);

            if (node->values[i] == value) {
                node->values.erase(node->values.begin() + i);
                --size_;

                KIT_COUNT(stats_, moves);

                prune(node);
                return true;
            }
        }

        return false;
    }

    // Remove every value stored at an exact topic.
    bool erase_topic(const std::string& topic) {
        Node* node = find_node(topic);

        if (node == nullptr || node->values.empty())
            return false;

        size_ -= node->values.size();
        node->values.clear();

        prune(node);
        return true;
    }

    // Remove all nodes and values, keeping the root.
    void clear() {
        destroy_children(root_);
        size_ = 0;
    }

    bool empty() const {
        return size_ == 0;
    }

    // Bytes in one trie node, for the M5 memory estimate (heap data such as the
    // segment string and the payload vector's storage are counted separately)
    static constexpr std::size_t node_bytes() {
        return sizeof(Node);
    }

    std::size_t size() const {
        return size_;
    }

    const kit::Counters& stats() const {
        return stats_;
    }

    void reset_stats() {
        stats_.reset();
    }

    // Check the trie's structural invariants.
    bool check_invariants() const {
        if (root_ == nullptr || root_->parent != nullptr)
            return false;

        std::size_t count = 0;

        if (!check_node(root_, count))
            return false;

        return count == size_;
    }
};

} // namespace team6
