Topic Tree:
Finds which users are subscribed to the published topic. A big reason for using a Topic Tree is becasue if someone subscribes to a parent topic, they also receive notifications for all its child topics. A trie is designed for prefix searches. Since our topics are hierarchical, we can find all relevant subscribers without searching through every subscription in the application.

insert() - Add a subscription to a topic
find() - Find subscriptions to one exact topic
find_prefixes() - Find subscriptions to the topic and its parents
erase() - Remove one subscription
erase_topic() - Remove all subscriptions for a topi



AvlTree:
We used an AvlTree to organize things by order. We use it to store scheduled events using their delivery times as keys. It also tracks price thresholds.

insert() - Insert a key and associated value
find() - Find values associated with a key
erase() - Remove one key/value pair
erase_key() - Remove an entire key
lower_bound() - Find the first key greater than or equal to a target
begin() / end() - Iterate through keys in sorted order



DList:
This is used for storing information. A doubly linked list is a good choice of data structure because it has O(1) insert and deletion. We only care about the last K alerts, so when more K + 1 alerts come in, we delete the node in front and add teh new node in the back. Our inbox needs frequent additions at the end and removals at the beginning. A doubly linked list handles both efficiently.

Functions in DList class:
push_back() - Add an alert to the end
push_front() - Add an alert to the beginning
pop_front() - Remove the oldest alert
pop_back() - Remove the newest alert
erase() - Remove a specific node
find() - Search for a value