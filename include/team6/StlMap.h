#pragma once

#include <cstddef> // std::size_t
#include <map>
#include "kit/counters.h"

namespace team6 {

    /* 
     * StlMap<K, V>: A std::map wrapped in the same interface as AvlTree
     * K must have operator< because keys are unique and kept in ascending order
     * Invariants: None of our own because std::map keeps itself sorted and balanced
     */
    template <class K, class V> 
    class StlMap {
    public:
        // Postcondition: (key, value) stored if key absent and size() is one larger
        // Returns true if inserted or false if key already present
        bool insert(const K& key, const V& value) {
            auto result = items_.insert({key, value});
            
            if (result.second)
                KIT_COUNT(stats_, allocations); // Counts one allocation

            return result.second;
        }

        // Postcondition: Key is no longer stored
        // Returns true if something was removed or false if key already absent
        bool erase(const K& key) { return (items_.erase(key) == 1); }

        // Returns a pointer to the value stored under key or nullptr if absent
        // Pointer stays valid until key is erased
        V* find(const K& key) {
            auto it = items_.find(key);
            if (it == items_.end())
                return nullptr;

            return &it->second; // Address of the value
        }

        template <class F> 
        void for_each_in_range(const K& low, const K& high, F visitor) const {
            for (auto it = items_.lower_bound(low); it != items_.end() && !(high < it->first); ++it) {
                KIT_COUNT(stats_, visits); // Counts one visit
                visitor(it->first, it->second);
            }
        }

        std::size_t size() const { return items_.size(); }
        bool empty() const { return size() == 0; }

        void clear() { items_.clear(); }

        bool check_invariants() const { return true; } // std::map checks itself

        static const kit::Counters& stats() { return stats_; }
        static void reset_stats() { stats_ = kit::Counters{}; }

    private:
        struct CountingCompare {
            bool operator()(const K& left, const K& right) const {
                KIT_COUNT(stats_, comparisons);
                return left < right;
            }
        };

        std::map<K, V, CountingCompare> items_;
        // Shared set of counters for every StlMap<K, V> of the same K and V
        inline static kit::Counters stats_;
    };

} // namespace team6
