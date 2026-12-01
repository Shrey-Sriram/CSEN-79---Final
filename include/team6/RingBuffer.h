#pragma once

#include <cassert>
#include <cstddef>

#include "kit/counters.h"

namespace team6 {

    template <class T>
    class RingBuffer {
    public:
        // Makes an empty buffer that holds at most capacity items
        explicit RingBuffer(std::size_t capacity) 
            : data_(new T[capacity]), capacity_(capacity), size_(0), next_(0) {
            KIT_COUNT(stats_, allocations); // The fixed array
        }

        // Copy constructor for a new array with same items
        RingBuffer(const RingBuffer& other)
            : data_(new T[other.capacity_]), capacity_(other.capacity_),
              size_(other.size_), next_(other.next_) { // Creates new array for copy and copies the three counters
            KIT_COUNT(stats_, allocations);
            // Copies data
            for (std::size_t i = 0; i < capacity_; ++i)
                data_[i] = other.data_[i];
            KIT_COUNT_N(stats_, moves, capacity_);
        }

        // Destructor
        ~RingBuffer() { delete[] data_; }

        // Deep copy assignment
        RingBuffer& operator=(const RingBuffer& other) {
            if (this == &other) // Objects are already the same
                return *this;

            T* new_data = new T[other.capacity_]; // Creates new array for copy
            KIT_COUNT(stats_, allocations);

            // Copies data
            for (std::size_t i = 0; i < other.capacity_; ++i) {
                new_data[i] = other.data_[i];
            }
            KIT_COUNT_N(stats_, moves, other.capacity_);

            // Replaces data_ with new array
            delete[] data_;
            data_ = new_data;

            // Copies the three counters
            capacity_ = other.capacity_;
            size_ = other.size_;
            next_ = other.next_;

            return *this;
        }

        // Adds value and will overwrite the oldest when full
        void push(const T& value) {
            if (capacity_ == 0) // Empty array
                return;

            if (size_ == capacity_) // Full, so this overwrites the oldest
                KIT_COUNT_EXTRA(stats_, "overwrites");
            data_[next_] = value; // Sets the value
            KIT_COUNT(stats_, moves);

            next_ = (next_ + 1) % capacity_; // next_ wraps

            if (size_ < capacity_) {
                size_++;
            }
        }

        // Returns the i-th oldest item kept (0 = oldest)
        const T& at_oldest(std::size_t i) const {
            assert(i < size_);
            KIT_COUNT(stats_, visits);

            // Wraps around so it never goes negative
            std::size_t oldest = (next_ + capacity_ - size_) % capacity_; 

            return data_[(oldest + i) % capacity_]; // Item not a pointer
        }

        std::size_t size() const { return size_; }
        std::size_t capacity() const { return capacity_; }
        bool empty() const { return size() == 0; }

        // Operation counters: allocations, moves (items written), visits (items read), overwrites
        const kit::Counters& stats() const { return stats_; }
        void reset_stats() { stats_.reset(); }

        // True if the bookkeeping is consistent
        bool check_invariants() const {
            return (size_ <= capacity_) && (capacity_ > 0 ? next_ < capacity_ : true);
        }

    private:
        T* data_;
        std::size_t capacity_;
        std::size_t size_; // How many are kept
        std::size_t next_; // Slot the next push writes to
        mutable kit::Counters stats_; // mutable so const reads can count visits
    };

} // namespace team6