# Design Decision Records (DDRs)

## 1. Requirement

Users subscribe to hierarchical topics (`news/sports/soccer`) and to item prices; the service delivers alerts when something is published or a price drops.

- **TopicTrie:** a publication to `news/sports/soccer` must reach everyone subscribed to that topic or a parent (`news/sports`, `news`) and nobody else, at most once per user, decided by their deepest matching subscription.
- **DList:** each topic keeps its subscriber list; unsubscribing must not slow down as a topic gets popular.
- **AvlTree:** a new price must alert exactly the `below t` subscriptions with **new < t ≤ previous** (the first price counts as a drop from infinity), highest threshold first, then oldest first, without checking every threshold.
- **RingBuffer (extra):** each inbox keeps only the last K alerts (`--inbox K`, default 10).

`AlertService<Impl>` takes its `SubList`, `Topics` and `PriceIndex` types from a policy, so `--impl=main` (`DList`, `TopicTrie`, `AvlTree`) and `--impl=stl` (`std::list`, `std::unordered_map` of full paths, `std::map` wrappers) run the same logic on the same input.

## 2. Operations and Frequency

Workloads from `tools/gen_alerts` (seed 42): N subscriptions, then events. **W1** (Zipf topic popularity, ~15% price thresholds): ~70% PUB, 15% PRICE, 10% TICK, 3% UNSUB, 2% INBOX/HISTORY. **W2:** half of all users follow `news/world`. **W3:** ~95% of subscriptions are thresholds on one item and ~80% of events lower its price.

| Structure | Operation (command) | How often |
|---|---|---|
| TopicTrie | Visit every existing prefix (PUB); get or create a topic (SUB, UNSUB) | ~70% of events; once per subscription |
| DList | Append (SUB); remove by handle (UNSUB); visit all ids (PUB) | ~85% of SUBs; ~3% of events; every PUB |
| AvlTree | Insert (SUB below); range query (PRICE); remove (UNSUB) | ~15% of SUBs in W1, ~95% in W3; ~15% of events in W1, ~80% in W3 |
| RingBuffer | Push (every alert); read last n (INBOX) | every delivery; ~2% of events |

## 3. Candidates

- **DList** (chosen) vs **`std::list`** (measured alternative) vs **`std::vector`**. The vector reads fastest, but removing an id needs a search and a shift, and its indexes break as it grows, so it cannot give O(1) UNSUB. `push_back` returns a node handle that the subscription keeps, so `erase(handle)` never scans.
- **TopicTrie** (chosen: one node per segment, first-child/next-sibling links) vs **`std::unordered_map` of full paths** (measured alternative: hash each prefix) vs **a map scanned for prefixes** (ruled out: cost grows with the number of topics). The trie follows the hierarchy, shares prefixes, never creates nodes on PUB, and reports each prefix's depth, which PUB uses to pick the deepest match.
- **AvlTree** (chosen) vs **`std::map`** (measured alternative, red-black) vs **sorted `std::vector`** (O(n) inserts) vs **plain BST** (a chain on sorted input). Keys are `PriceKey { -threshold, id }`, so one ascending range query from `{-previous, 0}` to `{-(new + 1), max}` returns exactly the crossed thresholds, already in alert order.
- **RingBuffer** (chosen: fixed K slots, O(1) push, overwrites the oldest) vs **`std::deque`** (same Big-O, memory not fixed). Grown from the team's original `Inbox.h` and given a deep copy because users live in an `unordered_map`.

## 4. Prediction:
Note: All ratios are our time ÷ STL time at N = 100,000; above 1 means our structure is slower.

Our first predictions were committed in `09e2c92`, before any benchmark existed. The design changed afterwards (the DList moved from the inbox to the topic lists, and the AvlTree to price thresholds only), so the predictions below were revised for the final design in `7150bf2`, after a few early W1 test runs existed but before the measurements reported in part 5.

### DList vs. std::list

Both implementations perform around the same work when it comes to appending, erasing, and traversing. Typically, we see O(1) for the first two and O(n) for the latter (traversal). We predict that our implementation will have an expected overhead ratio at around 1.1:1 as compared to using the base std::list. While both have the same Big-O for every operation, DList counts allocations and moves that the STL implementation doesn't, specifically, during insertion and deletion, which we contend slightly complicates the process and contributes to the ~0.1 difference. Even when the counter is disabled, we still believe std::list will be faster because it might be simple but it was written by library experts. 

**Expected ratio at N = 100,000:** DList / `std::list` = 1.1:1

### TopicTrie vs. std::unordered_map of full paths

Our TopicTrie follows a sibling chain in order to find the required segment. For example, finding news/sports/soccer requires finding news, then sports, then soccer, which can definitely involve examining several siblings at each level (including internal nodes and leaves). Since STL’s unordered_map implementation is a hash map, it does one hash lookup per prefix, each costing O(L) to hash plus a substring allocation. The unordered_map scales well (average O(1) per lookup), but its costs are hashing whole strings, allocating the substrings, occasional rehashing as it grows, and more memory per entry. We store our payload in a vector<T>, so each node pays for a vector that holds just one list, an extra pointer hop and extra memory. We expect the trie's sibling scans to cost more than the map's few hash lookups, so the trie should be slower.

**Expected ratio at N = 100,000:** TopicTrie / `std::unordered_map` = 1.4:1

### AvlTree vs. std::map

Both are O(log n) for insert and erase, and O(log n + k) for the range query, so the difference is only constant factors. Our AvlTree implementation stores each key’s value in a separate vector. Creating a new key, therefore, allocates a tree node and storage for a vector’s initial value. Each key is unique because PriceKey includes the subscription id, so each vector only ever holds one id, and the flexibility of the vector adds some overhead without much benefit. The per-node value vectors may have additional overhead (additional allocations without a purpose). AVL balancing can keep the tree shallow for search efficiency, but insertions now must update heights and occasionally perform rotations, which adds up to our 1.8:1 guess.

**Expected ratio at N = 100,000:** AvlTree / `std::map` = 1.8:1

## Big-O Complexity Comparison

D = topic segments, L = topic length, S = siblings scanned per trie level, N = stored topics, n = elements, k = matches.

| Operation | Chosen | Measured alternative | Other candidate |
|---|---|---|---|
| Subscriber list: append / remove / visit | DList O(1) / O(1) by handle / O(n) | `std::list` O(1) / O(1) by iterator / O(n) | `std::vector` O(1) / O(n) / O(n) |
| Topics: get or create / visit prefixes | TopicTrie O(D × S) / O(D × S) | hash map O(L) / O(D × L) average | scanned map O(L) / O(N × L) |
| Prices: insert / remove / crossed thresholds | AvlTree O(log n) / O(log n) / O(log n + k) | `std::map` same | sorted vector O(n) / O(n) / O(log n + k); plain BST O(n) worst |

## 5. Measurement

Apple M4, 24 GB, macOS 15.7.4, Apple clang 17, Release `-O2`; seed 42; every command parsed **before** the clock starts; median of 5 runs. Timings use the counters-off build (`results/timings.csv`), counts the counters-on build (`results/results.csv`, `results/m1.csv`). Ratios are **our time ÷ STL time**, as in part 4.

### M1 — Operation counts (average per command, max in brackets; N = 100,000)

| Workload, command | Hand-built comparisons | STL comparisons | Hand-built visits | STL visits |
|---|---:|---:|---:|---:|
| W1 SUB | 36.8 (62) | 3.5 (31) | 35.2 (62) | 0 (0) |
| W1 PUB | 32.3 (62) | 2.9 (3) | 667 (10,090) | 635 (10,028) |
| W2 PUB | 35.5 (62) | 3.0 (3) | 3,360 (19,238) | 3,325 (19,176) |
| W3 PRICE | 459 (66,092) | 16.0 (20) | 459 (66,091) | 443 (66,074) |

The trie's extra comparisons are sibling-chain scans (up to 50 leaves per `news/<category>`). PUB visits are nearly equal because both lists walk every matching subscriber. The AvlTree range walk counts a comparison per key checked against the upper bound, while the `std::map` wrapper counts only its `lower_bound` search; keys reached are nearly equal. Every command type is in `results/m1.csv`.

### M2 — Scaling (ns per command, hand-built / STL; plots `results/plots/M2_W*.png`)

| Workload | N = 1,000 | N = 10,000 | N = 100,000 | N = 1,000,000 |
|---|---:|---:|---:|---:|
| W1 | 1,172 / 1,076 (1.09) | 1,974 / 1,965 (1.01) | 18,293 / 18,543 (0.99) | 33,817 / 31,994 (1.06) |
| W2 | 3,566 / 3,424 (1.04) | 5,999 / 6,047 (0.99) | 81,658 / 81,746 (1.00) | not run |
| W3 | 1,490 / 1,347 (1.11) | 2,317 / 2,274 (1.02) | 22,813 / 24,436 (0.93) | 32,664 / 33,578 (0.97) |

Time per command grows with N because each PUB reaches more subscribers, not because of the indexes. W2 at 1,000,000 needs tens of GB of memory (half of all users follow one topic), so it was not run; 1,000,000 runs use 10,000 events.

### M3 — One structure swapped (N = 100,000; plot `results/plots/M3_alternative_comparison.png`)

| Swap | W1 | W2 | W3 |
|---|---:|---:|---:|
| DList vs `std::list` | 1.00 | 1.03 | 0.86 |
| TopicTrie vs `unordered_map` | 1.04 | 0.93 | 0.96 |
| AvlTree vs `std::map` | 1.01 | 0.99 | 0.93 |

Each run swaps one structure and keeps the other two hand-built. Most differences are within about ±7%, close to run-to-run noise, because delivering alerts (building strings, inbox and history) dominates. W3 barely uses subscriber lists, so its 0.86 is noise. The plot uses the counters-on runs and labels the ratio as STL ÷ ours.

### M4 — Worst case (`bench/gen_m4.py`, ns per command)

| Pair | Workload | Hand-built | STL | Ours ÷ STL |
|---|---|---:|---:|---:|
| DList / `std::list` | 100,000 users on one topic, 10 publishes | 5,794 | 5,608 | 1.03 |
| TopicTrie / `unordered_map` | 10,000 siblings, 1,000 publishes to the first-created child | 32,913 | 386 | **85.3** |
| AvlTree / `std::map` | 100,000 thresholds inserted in sorted order, then a large drop | 574 | 575 | 1.00 |

New trie children go to the front of the sibling chain, so the first-created child is 10,000 nodes deep: 60,005,999 comparisons against 1,000 for the hash map. Sorted inserts would turn a plain BST into a chain; AVL rotations (99,983 recorded) keep it level with `std::map`.

### M5 — Memory (bytes per stored element, `./build/bench --m5`)

| Structure | Hand-built | STL |
|---|---:|---:|
| Subscriber id: DList / `std::list` node | 24 | 24 |
| Topic: TopicTrie node + its DList object / hash-map node + bucket | 152 (72 + 80) | 72 (64 + 8) |
| Threshold: AVL node + one-id vector / `std::map` node | 80 (64 + 16) | 56 |

Each DList object is 80 bytes because it carries its own counters (`std::list` is 24 and the STL counters are shared), and each AVL key pays for a second heap block for a vector that only ever holds one id. Supplementary whole-process memory from a Windows machine is in `results/memory.csv`.

## 6. Verdict

### DList
We keep DList: the saved node handle makes UNSUB O(1) without scanning the topic's subscribers. We predicted 1.1× and measured 1.03× on W2 (1.00 on W1). The gap is smaller than predicted because our timings compile the counters out, and both lists do the same work per subscriber: the nodes are the same 24 bytes and PUB visits are nearly identical (3,360 vs 3,325 per W2 publish). The hot-topic worst case also stays level (1.03×). The cost we did not predict is memory: each DList object is 80 bytes against 24 for `std::list`, because it carries its own counters.

### TopicTrie
We keep the trie because it matches the topic hierarchy and lets PUB find each user's deepest subscription in one walk. We predicted 1.4× and measured 1.04× on W1 (0.93 to 1.04 across workloads). The trie does about 10× more comparisons per SUB and PUB (32 to 37 against about 3), confirming our sibling-scan reasoning, but those comparisons are cheap next to delivering alerts, so whole-service time barely moved. The worst case exposes the weakness: with 10,000 siblings it is 85× slower than the hash map. It also uses 152 bytes per topic against 72. A faster child lookup (sorted children or a small hash per node) is the first thing we would change for wider hierarchies.

### AvlTree
We keep AVL for predictable O(log n) inserts and an ordered range query that returns crossed thresholds already sorted. We predicted 1.8× and measured 0.93× on W3, so the predicted slowdown did not appear. Rotations and the extra vector allocation are real (459 comparisons per W3 PRICE against 16, and 80 against 56 bytes per threshold), but each alert costs far more than a tree step, so they do not show in whole-service time. Sorted inserts, the worst case for an unbalanced tree, stayed level with `std::map` (1.00×). Storing one id per key instead of a vector would remove the extra allocation.

### Overall
The right Big-O did not make our structures faster than the STL, and the wrong constant factors did not make them slower: whole-service times stayed within about ±10% because alert delivery, inbox and history work is shared by both versions. The differences appear in operation counts, memory and worst cases: sibling-chain lookup in the trie, per-object counters in DList and per-key vectors in AVL. W2 was not measured at 1,000,000 subscriptions because of memory.
