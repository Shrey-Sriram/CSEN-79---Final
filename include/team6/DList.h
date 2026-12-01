
#pragma once

#include <cstddef>
#include <utility>
#include <optional>

#include "kit/counters.h"

namespace team6 {

template <typename T>
class DList {

public:

    // Node structure
    struct Node {
        T data;
        Node* prev;
        Node* next;

        explicit Node(const T& value)
            : data(value), prev(nullptr), next(nullptr) {}

        explicit Node(T&& value)
            : data(std::move(value)), prev(nullptr), next(nullptr) {}
    };

    using handle_type = Node*;

private:

    Node* head_;
    Node* tail_;
    std::size_t size_;

    mutable kit::Counters stats_;

    // Deletes all nodes without changing the counters.
    void destroy_nodes() noexcept {
        Node* current = head_;

        while (current != nullptr) {
            Node* next = current->next;
            delete current;
            current = next;
        }

        head_ = nullptr;
        tail_ = nullptr;
        size_ = 0;
    }

public:

    // Default constructor
    DList()
        : head_(nullptr), tail_(nullptr), size_(0) {}

    // Destructor
    ~DList() {
        destroy_nodes();
    }

    // Copy constructor: deep copy
    DList(const DList& other)
        : head_(nullptr), tail_(nullptr), size_(0) {

        Node* current = other.head_;

        while (current != nullptr) {
            push_back(current->data);
            current = current->next;
        }
    }

    // Copy assignment operator
    DList& operator=(const DList& other) {
        if (this != &other) {
            DList temp(other);
            swap_contents(temp);
            stats_ += temp.stats_;
        }

        return *this;
    }

    // Move constructor
    DList(DList&& other) noexcept
        : head_(other.head_),
          tail_(other.tail_),
          size_(other.size_),
          stats_(std::move(other.stats_)) {

        other.head_ = nullptr;
        other.tail_ = nullptr;
        other.size_ = 0;
    }

    // Move assignment operator
    DList& operator=(DList&& other) noexcept {
        if (this != &other) {
            destroy_nodes();

            head_ = other.head_;
            tail_ = other.tail_;
            size_ = other.size_;

            other.head_ = nullptr;
            other.tail_ = nullptr;
            other.size_ = 0;

            stats_ += other.stats_;
            KIT_COUNT(stats_, moves);
        }

        return *this;
    }

    // Insert at the end
    template <typename U>
    Node* push_back(U&& value) {
        Node* node = new Node(std::forward<U>(value));
        KIT_COUNT(stats_, allocations);

        node->prev = tail_;

        if (tail_ != nullptr) {
            tail_->next = node;
        } else {
            head_ = node;
        }

        tail_ = node;

        ++size_;
        KIT_COUNT(stats_, moves);

        return node;
    }

    // Calls visitor(value) for every element, from front to back.
    template <class Visitor>
    void for_each(Visitor visitor) const {
        const Node* current = head_;
        while (current != nullptr) {
            KIT_COUNT(stats_, visits);
            visitor(current->data);
            current = current->next;
        }
    }

    // Insert at the beginning
    template <typename U>
    Node* push_front(U&& value) {
        Node* node = new Node(std::forward<U>(value));
        KIT_COUNT(stats_, allocations);

        node->next = head_;

        if (head_ != nullptr) {
            head_->prev = node;
        } else {
            tail_ = node;
        }

        head_ = node;

        ++size_;
        KIT_COUNT(stats_, moves);

        return node;
    }

    // Remove the first element
    std::optional<T> pop_front() {
        if (head_ == nullptr) {
            return std::nullopt;
        }

        T value = std::move(head_->data);

        Node* old_head = head_;
        head_ = head_->next;

        if (head_ != nullptr) {
            head_->prev = nullptr;
        } else {
            tail_ = nullptr;
        }

        delete old_head;

        --size_;
        KIT_COUNT(stats_, moves);

        return value;
    }

    // Remove the last element
    std::optional<T> pop_back() {
        if (tail_ == nullptr) {
            return std::nullopt;
        }

        T value = std::move(tail_->data);

        Node* old_tail = tail_;
        tail_ = tail_->prev;

        if (tail_ != nullptr) {
            tail_->next = nullptr;
        } else {
            head_ = nullptr;
        }

        delete old_tail;

        --size_;
        KIT_COUNT(stats_, moves);

        return value;
    }

    // Remove a specific node in O(1).
    // The node must belong to this list.
    bool erase(Node* node) {
        if (node == nullptr) {
            return false;
        }

        if (node->prev != nullptr) {
            node->prev->next = node->next;
        } else {
            head_ = node->next;
        }

        if (node->next != nullptr) {
            node->next->prev = node->prev;
        } else {
            tail_ = node->prev;
        }

        delete node;

        --size_;
        KIT_COUNT(stats_, moves);

        return true;
    }

    // Find the first matching value
    Node* find(const T& value) {
        Node* current = head_;

        while (current != nullptr) {
            KIT_COUNT(stats_, visits);
            KIT_COUNT(stats_, comparisons);

            if (current->data == value) {
                return current;
            }

            current = current->next;
        }

        return nullptr;
    }

    // Access the first element
    T* front() {
        return (head_ != nullptr) ? &head_->data : nullptr;
    }

    const T* front() const {
        return (head_ != nullptr) ? &head_->data : nullptr;
    }

    // Access the last element
    T* back() {
        return (tail_ != nullptr) ? &tail_->data : nullptr;
    }

    const T* back() const {
        return (tail_ != nullptr) ? &tail_->data : nullptr;
    }

    Node* first_node() {
    return head_;
    }

    const Node* first_node() const {
        return head_;
    }

    Node* last_node() {
        return tail_;
    }

    const Node* last_node() const {
        return tail_;
    }

    // Remove all elements
    void clear() noexcept {
        Node* current = head_;

        while (current != nullptr) {
            KIT_COUNT(stats_, visits);

            Node* next = current->next;
            delete current;
            current = next;
        }

        head_ = nullptr;
        tail_ = nullptr;
        size_ = 0;
    }

    // Check whether the list is empty
    bool empty() const {
        return size_ == 0;
    }

    // Bytes in one list node, for the M5 memory estimate
    static constexpr std::size_t node_bytes() {
        return sizeof(Node);
    }

    // Return the number of elements
    std::size_t size() const {
        return size_;
    }

    // Return the counters
    const kit::Counters& stats() const {
        return stats_;
    }

    // Reset the counters
    void reset_stats() {
        stats_.reset();
    }

    // Swap the contents of two lists
    void swap_contents(DList& other) noexcept {
        using std::swap;

        swap(head_, other.head_);
        swap(tail_, other.tail_);
        swap(size_, other.size_);
    }

    // Check structural invariants
    bool check_invariants() const {

        // Empty list must have null head and tail
        if (size_ == 0) {
            return head_ == nullptr && tail_ == nullptr;
        }

        if (head_ == nullptr || tail_ == nullptr) {
            return false;
        }

        // Head and tail must have correct outer links
        if (head_->prev != nullptr || tail_->next != nullptr) {
            return false;
        }

        // Traverse forward
        std::size_t count = 0;
        Node* previous = nullptr;
        Node* current = head_;

        while (current != nullptr) {

            if (current->prev != previous) {
                return false;
            }

            previous = current;
            current = current->next;
            ++count;
        }

        if (previous != tail_ || count != size_) {
            return false;
        }

        // Traverse backward
        count = 0;
        Node* next = nullptr;
        current = tail_;

        while (current != nullptr) {

            if (current->next != next) {
                return false;
            }

            next = current;
            current = current->prev;
            ++count;
        }

        return next == head_ && count == size_;
    }
};

}
