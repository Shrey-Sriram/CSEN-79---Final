# Design Decision Records (DDRs)

## 1. Requirement

The app simulates an alert service from commands read on standard input. Users can subscribe to hierarchical topics for immediate or scheduled delivery, subscribe to price thresholds, publish messages, change prices, unsubscribe, advance the clock, and inspect inboxes or histories. It must follow the required output format and support both the hand-built and STL-backed implementations.

## 2. Operations and Frequency

The operation mix depends on the generated workload. W1 is the representative mix; W2 increases topic lookup and delivery pressure on one hot topic; W3 increases price-index insertions and range queries for one item.

- **DList:** append on each non-price subscription, erase on unsubscribe, and traverse matching subscriber lists on publication.
- **TopicTrie:** create topic paths on non-price subscriptions and visit existing prefixes on publication.
- **AvlTree:** insert and erase price-threshold keys on price subscription changes, and range-query thresholds on each price update.

## 3. Candidates

### DList

The app uses a DList as the subscriber list stored at each topic. Subscribing appends an ID, unsubscribing erases a node through its handle, and publishing walks the list. The inbox is a separate RingBuffer. The STL comparison is StlList, which wraps `std::list` and exposes the same operations.

Functions in DList class:
push_back() - Add a subscriber ID to the end
erase() - Remove a subscriber through its handle
for_each() - Visit subscriber IDs in insertion order

### TopicTrie

The TopicTrie maps hierarchical topic paths to subscriber lists. Publishing walks the published topic's existing prefixes, so a subscription to `news` can match `news/sports`. The STL comparison is StlTrie, which stores full topic strings in an `std::unordered_map` and looks up each prefix.

get_or_create() - Get or create the subscriber list for one exact topic
for_each_on_path() - Visit subscriber lists for existing topic prefixes


### AvlTree

The app uses an AvlTree as a price-threshold index. Its `PriceKey` orders thresholds from highest to lowest and uses the subscription ID to make keys unique. A price change visits the thresholds crossed by that change. The STL comparison is StlMap, which wraps `std::map` with the same range-query interface. Scheduled deliveries use a separate priority queue.

insert() - Add one price key and subscription ID
erase() - Remove one unique price key
for_each_in_range() - Visit crossed thresholds in sorted order
lower_bound() / begin() / end() - Find and iterate through sorted keys


## 4. Prediction

### DList vs. std::list

Both lists support constant-time append and erasure through a saved handle, with linear traversal. We expect their performance to be similar. `std::list` may have a small advantage from its standard-library implementation, while DList may benefit from the simpler node type used by this app.

**Expected ratio at N = 100,000:** DList / `std::list` = [team prediction].

### TopicTrie vs. std::unordered_map prefix lookup

Both structures check the published topic and its parent prefixes. TopicTrie follows path segments and scans sibling nodes at each level. StlTrie constructs and hashes each full prefix. We predict TopicTrie will be faster when sibling lists stay short, while the hash map may do well when topic segments have many siblings.

**Expected ratio at N = 100,000:** StlTrie / TopicTrie = [team prediction].

### AvlTree vs. std::map

Both structures are balanced search trees and support logarithmic insertion and removal, plus ordered range traversal. We expect similar asymptotic performance; the measurements will show whether the custom AVL implementation or `std::map` is faster for this price-index workload.

**Expected ratio at N = 100,000:** StlMap / AvlTree = [team prediction].

## Big-O Complexity Comparison

### DList vs. std::list

| Operation | DList | std::list |
|---|---:|---:|
| Append subscriber | O(1) | O(1) |
| Erase by saved handle | O(1) | O(1) by iterator |
| Search by value | O(N) | O(N) |
| Traverse subscribers | O(N) | O(N) |

### TopicTrie vs. std::unordered_map prefix lookup

Let L be the number of segments in the published topic and S the maximum number of sibling nodes examined at a trie level.

| Operation | TopicTrie | unordered_map prefix lookup |
|---|---:|---:|
| Get/create topic path | O(L x S) | O(1) average lookup after building the full string |
| Find matching prefixes | O(L x S) | O(L) average lookups, plus prefix-string construction and hashing |

*The unordered-map alternative checks each possible parent prefix separately; it does not scan all N topics.*

### AvlTree vs. std::map

| Operation | AvlTree | std::map |
|---|---:|---:|
| Insert price key | O(log N) | O(log N) |
| Remove price key | O(log N) | O(log N) |
| Find lower bound | O(log N) | O(log N) |
| Visit K crossed thresholds | O(log N + K) | O(log N + K) |

*K represents the number of crossed thresholds. The scheduled-delivery queue is outside this comparison.*

## 5. Measurement

### M1 — Operation Counts
- **DList:** TODO
- **TopicTrie:** TODO
- **AvlTree:** TODO

### M2 — Scaling
[Include runtime and operation counts for N = 1,000, 10,000, 100,000, and 1,000,000.]

TODO Insert M2 plots.

### M3 — Alternative Comparison
- **DList vs. std::list:** TODO
- **TopicTrie vs. unordered_map:** TODO
- **AvlTree vs. std::map:** TODO

TODO Insert M3 plots. 

### M4 — Worst Case
[Describe the worst-case workloads tested and their results.]

### M5 — Memory Usage
- **DList:** TODO
- **TopicTrie:** TODO
- **AvlTree:** TODO

TODO Include alternative structure comparisons

## 6. Verdict

### DList

TODO

### TopicTrie
TODO

### AvlTree
TODO

