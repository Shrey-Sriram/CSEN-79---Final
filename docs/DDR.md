# Design Decision Records (DDRs)

## 1. Requirement

[Describe what the app must do in user terms.]

## 2. Operations and Frequency

[Describe the operations this data structure needs to support and roughly how often each operation occurs.]

## 3. Candidates

### DList

This is used for storing information. A doubly linked list is a good choice of data structure because it has O(1) insert and deletion. We only care about the last K alerts, so when more K + 1 alerts come in, we delete the node in front and add teh new node in the back. Our inbox needs frequent additions at the end and removals at the beginning. A doubly linked list handles both efficiently.

Functions in DList class:
push_back() - Add an alert to the end
push_front() - Add an alert to the beginning
pop_front() - Remove the oldest alert
pop_back() - Remove the newest alert
erase() - Remove a specific node
find() - Search for a value

### TopicTrie

Finds which users are subscribed to the published topic. A big reason for using a Topic Tree is becasue if someone subscribes to a parent topic, they also receive notifications for all its child topics. A trie is designed for prefix searches. Since our topics are hierarchical, we can find all relevant subscribers without searching through every subscription in the application.

insert() - Add a subscription to a topic
find() - Find subscriptions to one exact topic
find_prefixes() - Find subscriptions to the topic and its parents
erase() - Remove one subscription
erase_topic() - Remove all subscriptions for a topi


### AvlTree

We used an AvlTree to organize things by order. We use it to store scheduled events using their delivery times as keys. It also tracks price thresholds.

insert() - Insert a key and associated value
find() - Find values associated with a key
erase() - Remove one key/value pair
erase_key() - Remove an entire key
lower_bound() - Find the first key greater than or equal to a target
begin() / end() - Iterate through keys in sorted order


## 4. Prediction

### DList vs. std::deque

We predict that `std::deque` will perform similarly or better than our custom doubly linked list for the inbox workload. Both structures support constant-time insertion at the back and removal at the front. Both also have O(N) search and traversal times. However, `std::deque` may be faster when traversing alerts because its elements are stored in blocks of memory rather than as separate nodes connected by pointers. We also expect the deque to use less memory per element because it does not need to store two pointers for every element. Overall, we predict that `std::deque` will perform slightly better for the inbox workload.

**Expected ratio at N = 100,000:** DList / deque = 0.9x.

### TopicTrie vs. std::unordered_map with prefix scanning

We predict that our TopicTrie will outperform an `std::unordered_map` approach that scans stored topics to find matching prefixes. The trie follows the topic hierarchy directly, allowing it to find matching prefixes without examining every stored topic. We expect this advantage to become more significant as the number of topics increases.

**Expected ratio at N = 100,000:** Alternative / TopicTrie = 3.0x.

### AvlTree vs. sorted std::vector

We predict that our AVL tree will perform better than a sorted vector when inserting and removing scheduled events because AVL operations take O(log N), while maintaining sorted order in a vector can require O(N) element shifting.

**Expected ratio at N = 100,000:** Sorted vector / AvlTree = 2.0x.

## Big-O Complexity Comparison

### DList vs. std::deque

| Operation | DList | std::deque |
|---|---:|---:|
| Insert at back | O(1) | O(1) amortized |
| Remove from front | O(1) | O(1) |
| Search for an alert | O(N) | O(N) |
| Traverse alerts | O(N) | O(N) |

### TopicTrie vs. std::unordered_map with prefix scanning

Let N be the number of stored topics and L be the length of the topic.

| Operation | TopicTrie | unordered_map with prefix scanning |
|---|---:|---:|
| Insert subscription | O(L + S) | O(L) average |
| Remove subscription | O(L + S) | O(L) average |
| Find matching topic prefixes | O(L × S) | O(N × L) |

*S represents the maximum number of sibling nodes examined at a trie level in our implementation.*

### AvlTree vs. sorted std::vector

| Operation | AvlTree | Sorted std::vector |
|---|---:|---:|
| Insert scheduled event | O(log N) | O(N) |
| Remove scheduled event | O(log N) | O(N) |
| Find next scheduled event | O(log N) | O(1) |
| Find matching price thresholds | O(log N + K) | O(N) |

*K represents the number of matching price thresholds.*

## 5. Measurement

### M1 — Operation Counts
- **DList:** TODO
- **TopicTrie:** TODO
- **AvlTree:** TODO

### M2 — Scaling
[Include runtime and operation counts for N = 1,000, 10,000, 100,000, and 1,000,000.]

TODO Insert M2 plots.

### M3 — Alternative Comparison
- **DList vs. deque:** TODO
- **TopicTrie vs. unordered_map:** TODO
- **AvlTree vs. sorted vector:** TODO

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

