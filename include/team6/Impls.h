#pragma once

#include <cstdint> // std::uint64_t
#include "team6/AvlTree.h"
#include "team6/DList.h"
#include "team6/StlList.h"
#include "team6/StlMap.h"
#include "team6/StlTrie.h"
#include "team6/TopicTrie.h"

namespace team6 {
    using SubId = std::uint64_t; // Subscription id in creation order starting from 0

    struct PriceKey {
        long long negative_threshold; // Minus the threshold (cents)
        SubId id;

        // Returns true if this key sorts before other
        bool operator<(const PriceKey& other) const {
            if (negative_threshold == other.negative_threshold)
                return id < other.id;
                
            return negative_threshold < other.negative_threshold;
        }
    };

    struct StlImpl {
        using SubList = StlList<SubId>;
        using Topics = StlTrie<SubList>; // Payload is list of subscribers
        using PriceIndex = StlMap<PriceKey, SubId>;
    };

    struct MainImpl {
        using SubList = DList<SubId>;
        using Topics = TopicTrie<SubList>;
        using PriceIndex = AvlTree<PriceKey, SubId>;
    };

    // Hybrid policies switch exactly one structure to its STL alternative.
    // These let M3 measure each substitution while holding the other two fixed.
    struct StlListImpl {
        using SubList = StlList<SubId>;
        using Topics = TopicTrie<SubList>;
        using PriceIndex = AvlTree<PriceKey, SubId>;
    };

    struct StlTopicsImpl {
        using SubList = DList<SubId>;
        using Topics = StlTrie<SubList>;
        using PriceIndex = AvlTree<PriceKey, SubId>;
    };

    struct StlPriceImpl {
        using SubList = DList<SubId>;
        using Topics = TopicTrie<SubList>;
        using PriceIndex = StlMap<PriceKey, SubId>;
    };

} // namespace team6
