#pragma once

#include <cstddef> // std::size_t
#include <iterator> // std::prev
#include <list>
#include <cassert> 
#include "kit/counters.h"

namespace team6 {

    /* 
     * StlList<T>: A std::list wrapped in the same interface as DList
     * Invariants: None of our own because std::list keeps itself consistent
     */
    template <class T> 
    class StlList {
    public:
        using handle_type = typename std::list<T>::iterator; // Handle to speed up search
        
        // Postcondition: Value is at the back and size() is one larger
        // Returns a handle to the new element
        handle_type push_back(const T& value) {
            KIT_COUNT(stats_, allocations); // Counts one allocation
            items_.push_back(value);

            return std::prev(items_.end());
        }

        // Precondition: Handle came from this list's push_back and has not been erased
        // Postcondition: The element is gone and size() is one smaller
        void erase(handle_type handle) {
            items_.erase(handle);
        }

        // Calls visitor(value) for every element
        template <class Visitor>
        void for_each(Visitor visitor) const {
            for (const T& value : items_) {
                KIT_COUNT(stats_, visits); // Counts one visit
                visitor(value);
            }
        }

        std::size_t size() const { return items_.size(); }
        bool empty() const { return size() == 0; }
        void clear() { items_.clear(); }

        // Precondition: The list is not empty
        const T& front() const { assert(!items_.empty()); return items_.front(); }
        const T& back() const { assert(!items_.empty()); return items_.back(); }

        bool check_invariants() const { return true; } // std::list checks itself

        static const kit::Counters& stats() { return stats_; }
        static void reset_stats() { stats_ = kit::Counters{}; }


    private:
        std::list<T> items_;
        // Shared set of counters for every StlList<T> of the same T
        inline static kit::Counters stats_;
    };

} // namespace team6