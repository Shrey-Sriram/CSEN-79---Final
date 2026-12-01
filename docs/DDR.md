# Design Decision Records (DDRs)

## 1. Requirement

The Subscription Alert Service lets users subscribe to hierarchical topics (`news/sports/soccer`) and to item prices, then delivers alerts when something is published or a price drops.

- **TopicTrie (owner: [name]):** a publication to `news/sports/soccer` must reach everyone subscribed to that topic or any parent of it (`news/sports`, `news`), and nobody else. Each user gets it at most once, decided by their most specific (deepest) subscription.
- **DList (owner: [name]):** each topic keeps the list of subscriptions on it. Unsubscribing must not slow down as a topic gets popular.
- **AvlTree (owner: [name]):** when a new price arrives, every `below t` subscription with **new < t ≤ previous** must alert (the first price counts as dropping from infinity), highest threshold first, then oldest subscription first. Subscriptions stay after firing and re-arm if the price climbs back up.
- **RingBuffer (owner: [name], extra structure):** INBOX shows each user's last K alerts (K = 10, or `--inbox K`).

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

### DList (owner: [name])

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

### TopicTrie (owner: [name])

Maps hierarchical topic paths to subscriber lists. Each node is one path segment, linked as first child / next sibling, and holds that topic's DList. Publishing walks only the existing prefixes of the published topic and never creates nodes.

Candidates:
- **TopicTrie (chosen):** one node per segment; a PUB walks D segments, scanning siblings at each level.
- **Hash map of full paths (StlTrie):** `std::u nordered_map` keyed by the full topic string; PUB builds and hashes each of the D prefixes. This is the measured comparison.
- **Hash map scanning every stored topic:** O(N × L) per PUB. Ruled out because the cost grows with the number of topics.

Why: the trie follows the topic hierarchy directly, shares common prefixes, and passes each prefix's depth to the visitor, which is exactly what PUB needs to pick each user's deepest match.

Functions in TopicTrie used by the app:
get_or_create() - Get the subscriber list for one exact topic, creating the path if missing
for_each_on_path() - Visit (depth, list) for every existing prefix of a topic, shortest first

### AvlTree (owner: [name])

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

### RingBuffer (owner: [name], extra structure)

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

### M1 — Operation Counts
- **DList:** TODO
- **TopicTrie:** TODO
- **AvlTree:** TODO

### M2 — Scaling
[Include runtime and operation counts for N = 1,000, 10,000, 100,000, and 1,000,000.]

TODO Insert M2 plots.

### M3 — Alternative Comparison
- **DList vs. std::list:** TODO
- **TopicTrie vs. unordered_map of full paths:** TODO
- **AvlTree vs. std::map:** TODO

TODO Insert M3 plots.

### M4 — Worst Case
[Describe the worst-case workloads tested and their results.]
- **DList:** TODO (suggested: W2, many UNSUBs from the hot topic)
- **TopicTrie:** TODO (suggested: W2, or many siblings at one level)
- **AvlTree:** TODO (suggested: thresholds inserted in sorted order)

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