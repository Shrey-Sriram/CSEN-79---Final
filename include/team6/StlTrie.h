#pragma once

#include <cstddef> // std::size_t
#include <string>
#include <unordered_map>
#include <cassert>
#include <functional>
#include "kit/counters.h"

namespace team6 {

    /* 
     * StlTrie<V>: The TopicTrie interface built on hash map keyed by the full topic path
     * Each prefix is looked up separately so there is no tree
     * V is the subscriber list kept for each topic
     * Invariants: None of our own because std::unordered_map keeps itself consistent
     */
    template <class V>
    class StlTrie {
    public:
        // Precondition: Topic is valid
        // Postcondition: topic has a payload. Creates new one if had none
        // Returns a reference to that payload
        V& get_or_create(const std::string& topic) {
            assert(!topic.empty()); // Not empty
            
            if (nodes_.find(topic) == nodes_.end())
                KIT_COUNT(stats_, allocations); // Counts one allocation

            return nodes_[topic]; // [] creates entry if missing
        }

        // Returns a pointer to payload of this topic or nullptr if absent
        V* find(const std::string& topic) {
            auto it = nodes_.find(topic);
            if (it == nodes_.end())
                return nullptr;

            return &it->second; // Address of the value
        }

        // Calls visitor(depth, payload) for every prefix of topic shortest first
        template <class Visitor>
        void for_each_on_path(const std::string& topic, Visitor visitor) {
            int depth = 0; // Number of prefix
            for (std::size_t i = 0; i <= topic.size(); ++i) {
                if (i == topic.size() || topic[i] == '/') { // End of segment
                    ++depth;
                    KIT_COUNT(stats_, visits); // Counts one visit
                    std::string prefix = topic.substr(0, i); // Gets actual prefix
                    
                    auto it = nodes_.find(prefix); // Can't do nodes_[prefix] or might create
                    if (it != nodes_.end()) // It exists
                        visitor(depth, it->second);
                }
            }
        }

        // Visit each stored payload without changing operation counters.
        template <class Visitor>
        void for_each_payload(Visitor visitor) const {
            for (const auto& entry : nodes_)
                visitor(entry.second);
        }

        // Returns how many topics are stored
        std::size_t node_count() const { return nodes_.size(); }

        // Remove every stored topic and payload.
        void clear() { nodes_.clear(); }

        bool check_invariants() const { return true; } // std::unordered_map checks itself

        static const kit::Counters& stats() { return stats_; }
        static void reset_stats() { stats_ = kit::Counters{}; }
        
    private:
        struct CountingHash {
            std::size_t operator()(const std::string& key) const {
                KIT_COUNT_EXTRA(stats_, "hash_calls");
                return std::hash<std::string>{}(key);
            }
        };

        struct CountingEqual {
            bool operator()(const std::string& left, const std::string& right) const {
                KIT_COUNT(stats_, comparisons);
                return left == right;
            }
        };

        std::unordered_map<std::string, V, CountingHash, CountingEqual> nodes_;
        // Shared set of counters for every StlTrie<V> of the same V
        inline static kit::Counters stats_;
    };

} // namespace team6
