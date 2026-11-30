#pragma once

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <deque>
#include <functional>
#include <queue>

#include "team6/Impls.h"
#include "team6/Parser.h"

namespace team6 {

    template <class Impl>
    class AlertService {
    public:
        AlertService(std::ostream& out, bool quiet, std::size_t inbox_k)
            : out_(out), quiet_(quiet), k_(inbox_k) {}

        void execute(const std::string& line) {
            Command cmd = parse(line);

            switch (cmd.type) {
                case team6::Cmd::Skip:
                    break; // Do nothing
                case team6::Cmd::Unknown:
                    print_line("ERROR unknown command");
                    break;
                case team6::Cmd::Bad:
                    print_line("ERROR bad command");
                    break;
                case team6::Cmd::Stats:
                    print_stats();
                    break;
                case team6::Cmd::Sub:
                    command_sub(cmd);
                    break;
                case team6::Cmd::Unsub:
                    command_unsub(cmd);
                    break;
                case team6::Cmd::Pub:
                    command_pub(cmd);
                    break;
                case team6::Cmd::Price:
                    command_price(cmd);
                    break;
                case team6::Cmd::Tick:
                    command_tick(cmd);
                    break;
                case team6::Cmd::Inbox:
                    command_inbox(cmd);
                    break;
                case team6::Cmd::History:
                    command_history(cmd);
                    break;
            }
        }

        // Prints even when quiet. Every line starts with "STATS "
        void print_stats() {
            // Straight to out_
            out_ << "STATS time " << format_time(now_) << '\n';
            out_ << "STATS subscriptions " << subscriptions_.size() << '\n';
            out_ << "STATS users " << users_.size() << '\n';
            out_ << "STATS publications " << publications_.size() << '\n';

            // TODO Real counters
        }

        // Current time in minutes since D0 00:00
        long long now() const { return now_; }

    private:
        struct Subscription {
            SubId id = 0;
            std::string user, topic, options_text;
            Delivery delivery = Delivery::Now;
            long long threshold = 0; // Below only, in cents
            long long period = 0, next_due = -1; // At/Every only, in minutes
            std::vector<std::size_t> held; // Indexes into publications_
            typename Impl::SubList::handle_type handle{}; // Now/At/Every only
        };

        struct User {
            std::deque<std::string> inbox; // Full ALERT lines, newest last
            std::vector<std::string> history;
            std::unordered_map<std::string, SubId> subs; // Topic -> sub id

            explicit User(std::size_t k) : inbox(k) {} // Constructor
        };

        struct ItemPrice {
            bool seen = false; // False means previous is +infinity
            long long last = 0; // Cents
            typename Impl::PriceIndex index;
        };

        struct Publication { std::string topic, message; };

        // Prints a line unless --quiet
        void print_line(const std::string& line) const {
            if (!quiet_) out_ << line << '\n';
        }

        // Returns the user, creating them with an inbox of size k_ if new
        User& get_user(const std::string& name) {
            return users_.try_emplace(name, k_).first->second;
        }

        void deliver(const std::string& user, const std::string& topic,
                     const std::string& message, long long time) {
            User& u = users_[user];
            std::string line = "ALERT " + format_time(time) + " " + user + " " 
                               + topic + " " + message;
            print_line(line);
            u.inbox.push(line);
            u.history.push_back(forat_time(time) + " ALERT " + topic + " " + message);
        }

        void command_sub(const std::vector<std::string>& words) {
            if (words.size() < 3) { emit("ERROR bad command"); return; }
            const std::string& user = words[1];
            const std::string& topic = words[2];
            if (!valid_topic(topic)) { emit("ERROR bad command"); return; }
            const auto* existing = subscriptions_by_topic_.find(topic);
            if (existing) {
                for (std::uint64_t id : *existing) {
                    auto it = subscriptions_.find(id);
                    if (it != subscriptions_.end() && it->second.user == user) {
                        emit("ERROR already subscribed " + user + " " + topic);
                        return;
                    }
                }
            }

            Subscription sub;
            sub.id = next_id_++;
            sub.user = user;
            sub.topic = topic;
            sub.order = next_order_++;

            if (words.size() == 3) {
                sub.mode = Mode::Immediate;
            } else if (words.size() == 5 && words[3] == "below") {
                if (!parse_price(words[4], sub.threshold)) { emit("ERROR bad command"); return; }
                sub.mode = Mode::Below;
            } else if (words.size() == 5 && words[3] == "at") {
                int clock = 0;
                if (!parse_clock(words[4], clock)) { emit("ERROR bad command"); return; }
                sub.mode = Mode::Daily;
                long long day_start = (now_ / 1440) * 1440;
                long long due = day_start + clock;
                if (due <= now_) due += 1440;
                sub.next_due = due;
            } else if (words.size() == 5 && words[3] == "every") {
                long long hours = 0;
                if (!parse_integer(words[4], hours) || hours <= 0 || hours > std::numeric_limits<long long>::max() / 60) {
                    emit("ERROR bad command"); return;
                }
                sub.mode = Mode::Interval;
                sub.interval = hours * 60;
                sub.next_due = now_ + sub.interval;
            } else {
                emit("ERROR bad command"); return;
            }

            std::uint64_t id = sub.id;
            auto inserted = subscriptions_.emplace(id, std::move(sub));
            subscriptions_by_topic_.insert(topic, id);
            Subscription& stored = inserted.first->second;
            if (stored.mode == Mode::Below)
                price_thresholds_.insert(PriceKey{topic, stored.threshold}, id);
            else if (stored.mode == Mode::Daily || stored.mode == Mode::Interval)
                schedule(stored, stored.next_due);

            std::string history = "SUB " + topic;
            if (stored.mode == Mode::Below) history += " below " + words[4];
            else if (stored.mode == Mode::Daily) history += " at " + words[4];
            else if (stored.mode == Mode::Interval) history += " every " + words[4];
            add_history(user, history);
            emit("OK SUB " + user + " " + topic);
        }

        void command_unsub(const std::vector<std::string>& words) {
            if (words.size() != 3 || !valid_topic(words[2])) { emit("ERROR bad command"); return; }
            const std::string& user = words[1];
            const std::string& topic = words[2];
            const auto* ids = subscriptions_by_topic_.find(topic);
            std::uint64_t found = 0;
            if (ids) {
                for (std::uint64_t id : *ids) {
                    auto it = subscriptions_.find(id);
                    if (it != subscriptions_.end() && it->second.user == user) { found = id; break; }
                }
            }
            if (found == 0) { emit("ERROR not subscribed " + user + " " + topic); return; }
            remove_subscription(found);
            add_history(user, "UNSUB " + topic);
            emit("OK UNSUB " + user + " " + topic);
        }

        void command_pub(const std::string& topic, const std::string& message) {
            if (!valid_topic(topic) || message.empty()) { emit("ERROR bad command"); return; }
            std::vector<std::uint64_t> matches = subscriptions_by_topic_.find_prefixes(topic);
            struct Choice { std::uint64_t id; std::size_t depth; std::uint64_t order; };
            std::unordered_map<std::string, Choice> chosen;
            for (std::uint64_t id : matches) {
                auto it = subscriptions_.find(id);
                if (it == subscriptions_.end() || it->second.mode == Mode::Below) continue;
                const Subscription& sub = it->second;
                Choice candidate{id, topic_depth(sub.topic), sub.order};
                auto current = chosen.find(sub.user);
                if (current == chosen.end() || candidate.depth > current->second.depth)
                    chosen[sub.user] = candidate;
            }
            std::vector<Choice> ordered;
            for (const auto& pair : chosen) ordered.push_back(pair.second);
            std::sort(ordered.begin(), ordered.end(), [](const Choice& a, const Choice& b) {
                return a.order < b.order;
            });
            if (ordered.empty()) return;
            ++publications_;
            for (const Choice& choice : ordered) {
                auto it = subscriptions_.find(choice.id);
                if (it == subscriptions_.end()) continue;
                Subscription& sub = it->second;
                if (sub.mode == Mode::Immediate) {
                    deliver(sub.user, topic, message, now_);
                } else {
                    sub.held.push_back(Publication{topic, message, publications_});
                }
            }
        }

        void command_price(const std::string& item, long long new_price) {
            ++price_changes_;
            auto previous = last_prices_.find(item);
            long long old_price = previous == last_prices_.end()
                ? std::numeric_limits<long long>::max() : previous->second;

            std::vector<std::pair<long long, std::uint64_t>> hits;
            PriceKey start{item, new_price == std::numeric_limits<long long>::max() ? new_price : new_price + 1};
            auto it = price_thresholds_.lower_bound(start);
            for (; it != price_thresholds_.end(); ++it) {
                const PriceKey& key = it->key;
                if (key.item != item || key.threshold > old_price) break;
                for (std::uint64_t id : it->values) hits.push_back({key.threshold, id});
            }
            last_prices_[item] = new_price;
            std::sort(hits.begin(), hits.end(), [this](const auto& a, const auto& b) {
                if (a.first != b.first) return a.first > b.first;
                auto ia = subscriptions_.find(a.second);
                auto ib = subscriptions_.find(b.second);
                std::uint64_t oa = ia == subscriptions_.end() ? 0 : ia->second.order;
                std::uint64_t ob = ib == subscriptions_.end() ? 0 : ib->second.order;
                return oa < ob;
            });
            for (const auto& hit : hits) {
                auto sub = subscriptions_.find(hit.second);
                if (sub == subscriptions_.end()) continue;
                deliver(sub->second.user, item,
                        "price " + price_string(new_price) + " below " + price_string(hit.first), now_);
            }
        }

        void command_tick(long long minutes) {
            long long target = now_ + minutes;
            if (target < now_) { emit("ERROR bad command"); return; }
            while (!scheduled_.empty()) {
                auto it = scheduled_.begin();
                long long due = it->key;
                if (due > target) break;
                std::vector<ScheduledRef> refs = it->values;
                scheduled_.erase_key(due);
                std::sort(refs.begin(), refs.end(), [this](const ScheduledRef& a, const ScheduledRef& b) {
                    auto ia = subscriptions_.find(a.id);
                    auto ib = subscriptions_.find(b.id);
                    std::uint64_t oa = ia == subscriptions_.end() ? 0 : ia->second.order;
                    std::uint64_t ob = ib == subscriptions_.end() ? 0 : ib->second.order;
                    return oa < ob;
                });
                now_ = due;
                for (const ScheduledRef& ref : refs) {
                    auto found = subscriptions_.find(ref.id);
                    if (found == subscriptions_.end()) continue;
                    Subscription& sub = found->second;
                    if (sub.generation != ref.generation || sub.next_due != due) continue;
                    std::vector<Publication> batch;
                    batch.swap(sub.held);
                    std::sort(batch.begin(), batch.end(), [](const Publication& a, const Publication& b) {
                        return a.order < b.order;
                    });
                    for (const Publication& publication : batch)
                        deliver(sub.user, publication.topic, publication.message, due);
                    if (sub.mode == Mode::Daily) schedule(sub, due + 1440);
                    else if (sub.mode == Mode::Interval) schedule(sub, due + sub.interval);
                }
            }
            now_ = target;
            emit("TIME " + time_string(now_));
        }

        void command_inbox(const std::vector<std::string>& words) {
            if (words.size() != 2 && words.size() != 3) { emit("ERROR bad command"); return; }
            long long requested = static_cast<long long>(inbox_limit_);
            if (words.size() == 3 && (!parse_integer(words[2], requested) || requested < 0)) {
                emit("ERROR bad command"); return;
            }
            auto found = users_.find(words[1]);
            if (found != users_.end()) {
                const auto& list = found->second->inbox;
                std::size_t skip = list.size() > static_cast<std::size_t>(requested)
                    ? list.size() - static_cast<std::size_t>(requested) : 0;
                const auto* node = list.first_node();
                while (node && skip--) node = node->next;
                while (node) {
                    const Alert& a = node->data;
                    emit("ALERT " + time_string(a.time) + " " + a.user + " " + a.topic + " " + a.message);
                    node = node->next;
                }
            }
            emit("END");
        }

        void command_history(const std::vector<std::string>& words) {
            if (words.size() != 2 && words.size() != 3) { emit("ERROR bad command"); return; }
            long long requested = std::numeric_limits<long long>::max();
            if (words.size() == 3 && (!parse_integer(words[2], requested) || requested < 0)) {
                emit("ERROR bad command"); return;
            }
            auto found = users_.find(words[1]);
            if (found != users_.end()) {
                const auto& list = found->second->history;
                std::size_t skip = requested == std::numeric_limits<long long>::max() ? 0 :
                    (list.size() > static_cast<std::size_t>(requested)
                        ? list.size() - static_cast<std::size_t>(requested) : 0);
                const auto* node = list.first_node();
                while (node && skip--) node = node->next;
                while (node) { emit(node->data); node = node->next; }
            }
            emit("END");
        }

        std::ostream& out_;
        bool quiet_;
        std::size_t k_; // Inbox size
        long long now_ = 0; // Minutes since D0 00:00
        std::uint64_t next_id_ = 0; // Next subscription id (creation order)

        typename Impl::Topics trie_; // Topic ->list of subscription ids
        std::unordered_map<SubId, Subscription> subscriptions_; // Every live subscription
        std::unordered_map<std::string, User> users_; // Name -> user
        std::unordered_map<std::string, ItemPrice> items_; // Item -> last price + thresholds
        std::priority_queue<std::pair<long long, SubId>,
                            std::vector<std::pair<long long, SubId>>,
                            std::greater<std::pair<long long, SubId>>> schedule_; // Min-heap (due, id)
        std::vector<Publication> publications_; // Every PUB, stored once
    };

} // namespace team6