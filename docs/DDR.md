# Design Decision Records (DDRs)

## 1. Requirement

The Subscription Alert Service lets users subscribe to hierarchical topics (`news/sports/soccer`) and to item prices, then delivers alerts when something is published or a price drops.

- **TopicTrie:** a publication to `news/sports/soccer` must reach everyone subscribed to that topic or any parent of it (`news/sports`, `news`), and nobody else. Each user gets it at most once, decided by their most specific (deepest) subscription.
- **DList:** each topic keeps the list of subscriptions on it. Unsubscribing must not slow down as a topic gets popular.
- **AvlTree:** when a new price arrives, every `below t` subscription with **new < t ≤ previous** must alert (the first price counts as dropping from infinity), highest threshold first, then oldest subscription first. Subscriptions stay after firing and re-arm if the price climbs back up.
- **RingBuffer (extra structure):** INBOX shows each user's last K alerts (K = 10, or `--inbox K`).

All structures are swapped in through one template policy: `AlertService<Impl>` asks `Impl` for `SubList`, `Topics` and `PriceIndex`. `--impl=main` uses the hand-built structures and `--impl=stl` uses the STL versions, on identical input.

| Policy | SubList | Topics | PriceIndex |
|---|---|---|---|
| `MainImpl` | `DList<SubId>` | `TopicTrie<SubList>` | `AvlTree<PriceKey, SubId>` |
| `StlImpl` | `StlList<SubId>` (`std::list`) | `StlTrie<SubList>` (`std::unordered_map` of full paths) | `StlMap<PriceKey, SubId>` (`std::map`) |

## 2. Operations and Frequency

Workloads come from `tools/gen_alerts`: N subscriptions are created first, then the events.

- **W1 realistic:** subscriptions follow a Zipf curve over 512 leaf topics; about 3% are to broad parents like `news`; about 15% are price thresholds. Events are about **70% PUB, 15% PRICE, 10% TICK 30, 3% UNSUB, 2% INBOX/HISTORY**.
- **W2 hot topic:** half of all users subscribe to `news/world`, so one topic holds a very long subscriber list.
- **W3 price storm:** about 95% of subscriptions are price thresholds on one item, and about 80% of events lower that item's price step by step.

| Structure | Operation | Command | How often |
|---|---|---|---|
| TopicTrie | Visit every existing prefix of a topic | PUB | ~70% of events (most common) |
| TopicTrie | Get or create one topic's list | SUB, UNSUB | once per subscription; ~3% of events |
| DList | Append an id | SUB | ~85% of SUBs (all non-price ones) |
| DList | Remove one id | UNSUB | ~3% of events |
| DList | Visit every id | PUB | once per matching prefix on every PUB |
| AvlTree | Insert a threshold | SUB ... below | ~15% of SUBs in W1, ~95% in W3 |
| AvlTree | Remove a threshold | UNSUB | rare |
| AvlTree | Range query of crossed thresholds | PRICE | ~15% of events in W1, ~80% in W3 |
| RingBuffer | Add an alert / read the last n | every ALERT / INBOX | every delivery / ~2% of events |

## 3. Candidates

### DList

One list of subscription ids per topic node. SUB appends an id, UNSUB erases it through the handle saved at SUB time, and PUB walks the list. The inbox is a separate RingBuffer.

Candidates:
- **DList (chosen):** append O(1), erase by handle O(1), walk O(n).
- **`std::list` (StlList):** same Big-O, STL-built. This is the measured comparison.
- **`std::vector`:** append O(1) amortized, but erasing means finding the id (O(n)) and shifting the rest (O(n)); saved indexes or pointers break when it grows, so there is no O(1) UNSUB.

Why: the saved handle makes UNSUB O(1) however long the list is, which matters most for a hot topic (W2).

Functions in DList used by the app:
push_back() - Append a subscriber id and return a handle to its node, O(1)
erase() - Remove a subscriber through its handle, O(1)
for_each() - Visit subscriber ids in insertion order, O(n)

### TopicTrie

Maps hierarchical topic paths to subscriber lists. Each node is one path segment, linked as first child / next sibling, and holds that topic's DList. Publishing walks only the existing prefixes of the published topic and never creates nodes.

Candidates:
- **TopicTrie (chosen):** one node per segment; a PUB walks D segments, scanning siblings at each level.
- **Hash map of full paths (StlTrie):** `std::u nordered_map` keyed by the full topic string; PUB builds and hashes each of the D prefixes. This is the measured comparison.
- **Hash map scanning every stored topic:** O(N × L) per PUB. Ruled out because the cost grows with the number of topics.

Why: the trie follows the topic hierarchy directly, shares common prefixes, and passes each prefix's depth to the visitor, which is exactly what PUB needs to pick each user's deepest match.

Functions in TopicTrie used by the app:
get_or_create() - Get the subscriber list for one exact topic, creating the path if missing
for_each_on_path() - Visit (depth, list) for every existing prefix of a topic, shortest first

### AvlTree

One tree per item holding its `below` thresholds, keyed by `PriceKey { -threshold, id }`. Storing the negative threshold makes an ascending walk give the highest threshold first; the id breaks ties by creation order and makes every key unique. A PRICE change runs one range query from `{-previous, 0}` to `{-(new + 1), UINT64_MAX}`, which returns exactly the crossed thresholds, already in order. Scheduled deliveries use a separate `std::priority_queue`.

Candidates:
- **AvlTree (chosen):** insert, erase O(log n); range query O(log n + k).
- **`std::map` (StlMap):** a red-black tree with the same Big-O. This is the measured comparison.
- **Sorted `std::vector`:** range query O(log n + k), but insert and erase O(n) because of shifting.
- **Plain BST (no balancing):** O(n) per operation when thresholds arrive in sorted order (it becomes a chain).

Why: balancing keeps every operation O(log n) whatever order thresholds arrive in, and an ordered range walk returns the crossed thresholds without a sort.

Functions in AvlTree used by the app:
insert() - Add one price key and subscription id, O(log n)
erase() - Remove one unique price key, O(log n)
for_each_in_range() - Visit every key in [low, high] in sorted order, O(log n + k)

### RingBuffer

Each user's last K alert lines in a fixed array that overwrites the oldest when full. It grew out of the team's original `Inbox.h`, made generic and given a deep copy (rule of three), because users live in an `unordered_map` that copies them.

Candidates:
- **RingBuffer (chosen):** add O(1), read the i-th oldest O(1), fixed memory of K slots.
- **`std::deque` with `pop_front`:** add O(1) amortized, but memory grows and shrinks in blocks.

Functions in RingBuffer used by the app:
push() - Add an alert line, overwriting the oldest when full, O(1)
at_oldest() - Return the i-th oldest line kept, O(1)
size() - Number of lines kept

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

### DList vs. std::list

| Operation | DList | std::list | std::vector |
|---|---:|---:|---:|
| Append subscriber (SUB) | O(1) | O(1) | O(1) amortized |
| Remove subscriber (UNSUB) | O(1) by handle | O(1) by iterator | O(n) |
| Visit all subscribers (PUB) | O(n) | O(n) | O(n) |

### TopicTrie vs. std::unordered_map of full paths

Let D be the number of segments in the topic, L the topic length, S the siblings scanned per trie level, and N the number of stored topics.

| Operation | TopicTrie | unordered_map of full paths | unordered_map, scan all topics |
|---|---:|---:|---:|
| Get or create a topic (SUB) | O(D × S) | O(L) average | O(L) average |
| Visit every prefix (PUB) | O(D × S) | O(D × L) average | O(N × L) |

### AvlTree vs. std::map

Let n be the thresholds on one item and k the thresholds crossed.

| Operation | AvlTree | std::map | Sorted std::vector | Plain BST (worst) |
|---|---:|---:|---:|---:|
| Insert threshold | O(log n) | O(log n) | O(n) | O(n) |
| Remove threshold | O(log n) | O(log n) | O(n) | O(n) |
| Find crossed thresholds | O(log n + k) | O(log n + k) | O(log n + k) | O(n) |

## 5. Measurement

All numbers come from `bash bench/run_all.sh` (seed 42) plus the one-structure swaps and M4 inputs described in the README, on an Apple M4 (24 GB, macOS 15.7.4, Apple clang 17, Release `-O2`). Every command is parsed **before** the clock starts; each timing is the median of 5 runs. Timings use the counters-OFF build (`results/timings.csv`); operation counts use the counters-ON build (`results/results.csv`, `results/m1.csv`). Ratios below use the same direction as our predictions: **our time ÷ STL time** (above 1 means ours is slower).

### M1 — Operation Counts
Average and maximum work per command, per command type, from one replay of each 100,000-subscription workload (`results/m1.csv`; `total` row = all three structures). Comparisons are key/segment comparisons; visits are nodes or elements touched.

| Workload, command | Hand-built avg comparisons (max) | STL avg comparisons (max) | Hand-built avg visits (max) | STL avg visits (max) |
|---|---:|---:|---:|---:|
| W1 SUB | 36.8 (62) | 3.5 (31) | 35.2 (62) | 0 (0) |
| W1 UNSUB | 36.4 (62) | 3.2 (14) | 34.6 (62) | 0 (0) |
| W1 PUB | 32.3 (62) | 2.9 (3) | 667 (10,090) | 635 (10,028) |
| W1 PRICE | 16.5 (556) | 8.8 (16) | 16.0 (555) | 8.0 (543) |
| W2 PUB | 35.5 (62) | 3.0 (3) | 3,360 (19,238) | 3,325 (19,176) |
| W3 SUB | 24.9 (62) | 20.8 (37) | 4.4 (62) | 0 (0) |
| W3 PRICE | 459 (66,092) | 16.0 (20) | 459 (66,091) | 443 (66,074) |

- **TopicTrie:** about 32–37 comparisons per SUB/UNSUB/PUB from scanning sibling chains (up to 50 leaves under each `news/<category>`), against about 3 hash-key comparisons for the hash map.
- **DList:** PUB visits are almost identical for both lists (667 vs 635 on W1, 3,360 vs 3,325 on W2): both walk every subscriber of each matching topic. UNSUB visits are 0 for `std::list` and small for DList because both erase through the saved handle.
- **AvlTree:** W3 PRICE averages 459 comparisons (max 66,092 on the first large drop) against 16 for `std::map`. Our range walk counts a comparison for every key it checks against the upper bound, while the `std::map` wrapper only counts the `lower_bound` search; visits (keys reached) are nearly equal (459 vs 443).
- TICK, INBOX and HISTORY touch none of the three structures (0 comparisons, 0 visits).

### M2 — Scaling
Time per replayed command (counters OFF), N = subscriptions, events = max(1,000, N/10) capped at 10,000. Plots: `results/plots/M2_W1.png`, `M2_W2.png`, `M2_W3.png` (log-log, time and operation counts).

| Workload | N = 1,000 | N = 10,000 | N = 100,000 | N = 1,000,000 |
|---|---:|---:|---:|---:|
| W1 hand-built / STL (ns) | 1,172 / 1,076 | 1,974 / 1,965 | 18,293 / 18,543 | 33,817 / 31,994 |
| W1 ours ÷ STL | 1.09 | 1.01 | 0.99 | 1.06 |
| W2 hand-built / STL (ns) | 3,566 / 3,424 | 5,999 / 6,047 | 81,658 / 81,746 | not run |
| W2 ours ÷ STL | 1.04 | 0.99 | 1.00 | — |
| W3 hand-built / STL (ns) | 1,490 / 1,347 | 2,317 / 2,274 | 22,813 / 24,436 | 32,664 / 33,578 |
| W3 ours ÷ STL | 1.11 | 1.02 | 0.93 | 0.97 |

Time per command grows with N because each PUB reaches more subscribers (fan-out grows with N), not because of the index structures. W2 was not run at 1,000,000: half of all users follow one topic, so its alerts need tens of GB of memory. The 1,000,000 runs use 10,000 events.

### M3 — Alternative Comparison
At N = 100,000 (110,000 commands), each run replaced **one** hand-built structure with its STL alternative while the other two stayed hand-built (counters OFF, median of 5). Whole-service time, so the ratio shows the effect of that one swap on the full app. Plot: `results/plots/M3_alternative_comparison.png`.

| Swap | W1 ours ÷ STL | W2 ours ÷ STL | W3 ours ÷ STL |
|---|---:|---:|---:|
| DList vs `std::list` | 1.00 | 1.03 | 0.86 |
| TopicTrie vs `unordered_map` of full paths | 1.04 | 0.93 | 0.96 |
| AvlTree vs `std::map` | 1.01 | 0.99 | 0.93 |

Most differences are within about ±7%, which is close to run-to-run noise for these multi-second replays; the swapped structure is a small part of the total work, which is dominated by delivering alerts (building strings, inbox and history). W3 hardly uses the subscriber lists, so its 0.86 for DList is likely noise rather than a list effect. The M3 plot shows the counters-ON runs on each structure's main workload and labels the ratio the other way (STL ÷ ours).

### M4 — Worst Case
Inputs from `python3 bench/gen_m4.py` (default sizes), each run with the hand-built structure and with only that structure swapped to STL (counters OFF, median of 5).

| Pair | Adversarial workload | Hand-built ns/command | STL ns/command | Ours ÷ STL |
|---|---|---:|---:|---:|
| DList / `std::list` | 100,000 users on one topic, then 10 publishes | 5,794 | 5,608 | 1.03 |
| TopicTrie / `unordered_map` | 10,000 siblings, 1,000 publishes to the first-created child | 32,913 | 386 | **85.3** |
| AvlTree / `std::map` | 100,000 thresholds inserted in sorted key order, then a large price drop | 574 | 575 | 1.00 |

- **TopicTrie is the structure this hurts:** new children are linked at the front of the sibling chain, so the first-created child sits at the end of a 10,000-node chain. The trie recorded 60,005,999 comparisons against 1,000 for the hash map.
- **AvlTree holds up:** sorted inserts would turn a plain BST into a chain, but AVL rotations (99,983 recorded moves) keep it balanced, so it matches `std::map`.
- **DList:** both lists visit all 100,000 subscribers on each publish (1,200,028 visits each); the time is the same.

### M5 — Memory Usage
Bytes per stored element from `./build/bench --m5` (`results/m5.csv`): `sizeof` of our real nodes and of the standard library's node layout on this compiler, plus each element's extra heap block.

| Structure | Element | Hand-built bytes | STL bytes | At 100,000 elements |
|---|---|---:|---:|---|
| DList vs `std::list` | subscriber id | 24 | 24 | 2.4 MB vs 2.4 MB |
| TopicTrie vs `unordered_map` | topic | 152 (72 node + 80 for the DList object) | 72 (64 node + 8 bucket) | 15.2 MB vs 7.2 MB |
| AvlTree vs `std::map` | threshold | 80 (64 node + 16 for the one-id vector) | 56 | 8.0 MB vs 5.6 MB |

- A DList node and a `std::list` node are the same size (id + 2 pointers). Each DList *object* is 80 bytes because it carries its own counters, while `std::list` is 24 bytes and the STL wrapper's counters are shared; that is most of the trie's per-topic difference.
- The AvlTree stores each key's ids in a vector, so every threshold pays for a second heap block even though it only ever holds one id.

Supplementary: `results/memory.csv` has whole-process peak memory for the M4 inputs, measured earlier on a Windows machine (GCC/MSYS2) with `bench/measure_memory.ps1`. All three STL swaps used 0.4–2.4% less peak memory.

## 6. Verdict

# DList
    We kept DList because saved node handles support O(1) removal without scanning subscribers. On W2, the all-custom service took approximately 1.03× the time of the std::list replacement, closer than our predicted 1.1×. Both lists require the same subscriber traversal, and their nodes occupy 24 bytes on our machine. Our design meets the intended operation costs, although its per-list counters add memory overhead.

# TopicTrie
    TopicTrie naturally represents hierarchical subscriptions, but sibling scanning is its main weakness. On W1, the custom service took about 1.04× the hash-map replacement’s time, below our predicted 1.4×. However, the wide-sibling stress workload made it approximately 85× slower. This supports our explanation that branching matters. We would improve child lookup before using this implementation for a much wider topic hierarchy.

# AvlTree
    AVL balancing kept sorted threshold insertions efficient. The custom service performed almost identically to the std::map replacement on M4, so our predicted 1.8× slowdown did not appear. Per-key vectors still increased estimated storage from 56 to 80 bytes per threshold. We kept AVL for predictable ordered queries, with simpler value storage as a future improvement.

# Overall
    Our measurements show that appropriate operation costs do not guarantee faster execution than STL. Whole-service timings often differed only slightly because alert delivery and history storage contribute substantial shared work. The project combines working delivery rules with tested custom structures, while exposing clear limitations: sibling-chain lookup, memory overhead, and the uncompleted million-subscription W2 run.
