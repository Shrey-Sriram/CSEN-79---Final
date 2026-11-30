#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <deque>
#include <functional>
#include <queue>

#include "team6/AvlTree.h"
#include "team6/DList.h"
#include "team6/TopicTrie.h"
#include "team6/Impls.h"
#include "team6/Parser.h"

namespace team6 {

    template <class Impl>
    class AlertService {
     public:
        explicit AlertService(ostream& out, bool quiet, std::size_t inbox_k)
            : inbox_limit_(inbox_limit), quiet_(quiet) {}

        void execute(const std::string& line) {
            
        }

        void print_stats() {}

        long long now() const {

        }
        // void run(std::istream& input) {
        //     std::string line;
        //     while (std::getline(input, line)) {
        //         if (line.empty()) continue;
        //         std::size_t first = line.find_first_not_of(" \t\r\n");
        //         if (first == std::string::npos || line[first] == '#') continue;
        //         ++commands_;
        //         std::vector<std::string> words = split_words(line);
        //         if (words.empty()) continue;
        //         const std::string& command = words[0];
        //         if (command == "SUB") {
        //             command_sub(words);
        //         } else if (command == "UNSUB") {
        //             command_unsub(words);
        //         } else if (command == "PUB") {
        //             if (words.size() < 3) { emit("ERROR bad command"); continue; }
        //             std::size_t command_start = line.find_first_not_of(" \t");
        //             std::size_t command_end = line.find_first_of(" \t", command_start);
        //             if (command_end == std::string::npos) { emit("ERROR bad command"); continue; }
        //             std::size_t topic_start = line.find_first_not_of(" \t", command_end);
        //             if (topic_start == std::string::npos) { emit("ERROR bad command"); continue; }
        //             std::size_t topic_end = line.find_first_of(" \t", topic_start);
        //             if (topic_end == std::string::npos) { emit("ERROR bad command"); continue; }
        //             std::size_t message_start = line.find_first_not_of(" \t", topic_end);
        //             if (message_start == std::string::npos) { emit("ERROR bad command"); continue; }
        //             command_pub(words[1], line.substr(message_start));
        //         } else if (command == "PRICE") {
        //             long long price = 0;
        //             if (words.size() != 3 || !parse_price(words[2], price)) emit("ERROR bad command");
        //             else command_price(words[1], price);
        //         } else if (command == "TICK") {
        //             long long minutes = 0;
        //             if (words.size() != 2 || !parse_integer(words[1], minutes) || minutes < 0)
        //                 emit("ERROR bad command");
        //             else command_tick(minutes);
        //         } else if (command == "INBOX") {
        //             command_inbox(words);
        //         } else if (command == "HISTORY") {
        //             command_history(words);
        //         } else if (command == "STATS") {
        //             std::cout << "STATS commands " << commands_
        //                     << " subscriptions " << subscriptions_.size()
        //                     << " alerts " << alerts_
        //                     << " publications " << publications_
        //                     << " price_changes " << price_changes_
        //                     << " trie_values " << subscriptions_by_topic_.size()
        //                     << " scheduled_values " << scheduled_.size()
        //                     << " threshold_values " << price_thresholds_.size() << '\n';
        //         } else {
        //             emit("ERROR unknown command");
        //         }
        //     }
        // }

    private:
        struct Alert {
            long long time;
            std::string user;
            std::string topic;
            std::string message;
        };

        struct Subscription {
            SubId id = 0;
            std::string user, topic, options_text;
            Delivery delivery = Delivery::Now;
            long long threshold = 0;                      // Below only, in cents
            long long period = 0, next_due = -1;          // At/Every only, in minutes
            std::vector<std::size_t> held;                // Indexes into pubs_
            typename Impl::SubList::handle_type handle{}; // Now/At/Every only
        };

        struct User {
            std::deque<std::string> inbox;                // Full ALERT lines, newest last
            std::vector<std::string> history;
            std::unordered_map<std::string, SubId> subs;  // Topic -> sub id
        };

        struct ItemPrice {
            bool seen = false;                            // False means previous is +infinity
            long long last = 0;                           // Cents
            typename Impl::PriceIndex index;
        };

        struct Publication {
            std::string topic;
            std::string message;
        };

        TopicTrie<std::uint64_t> subscriptions_by_topic_;
        AvlTree<long long, ScheduledRef> scheduled_;
        AvlTree<PriceKey, std::uint64_t> price_thresholds_;

        std::unordered_map<std::uint64_t, Subscription> subscriptions_;
        std::unordered_map<std::string, std::unique_ptr<UserRecord>> users_;
        std::unordered_map<std::string, long long> last_prices_;

        std::uint64_t next_id_ = 1;
        std::uint64_t next_order_ = 1;
        long long now_ = 0;
        std::size_t inbox_limit_ = 10;
        bool quiet_ = false;

        std::uint64_t commands_ = 0;
        std::uint64_t alerts_ = 0;
        std::uint64_t publications_ = 0;
        std::uint64_t price_changes_ = 0;

        static std::string time_string(long long minute) {
            long long day = minute / 1440;
            long long within = minute % 1440;
            int hour = static_cast<int>(within / 60);
            int mins = static_cast<int>(within % 60);
            std::ostringstream out;
            out << 'D' << day << ' ' << std::setfill('0') << std::setw(2)
                << hour << ':' << std::setw(2) << mins;
            return out.str();
        }

        static bool parse_clock(const std::string& value, int& minutes) {
            if (value.size() != 5 || value[2] != ':') return false;
            if (!std::isdigit(static_cast<unsigned char>(value[0])) ||
                !std::isdigit(static_cast<unsigned char>(value[1])) ||
                !std::isdigit(static_cast<unsigned char>(value[3])) ||
                !std::isdigit(static_cast<unsigned char>(value[4]))) return false;
            int hour = (value[0] - '0') * 10 + value[1] - '0';
            int minute = (value[3] - '0') * 10 + value[4] - '0';
            if (hour > 23 || minute > 59) return false;
            minutes = hour * 60 + minute;
            return true;
        }

        static bool parse_integer(const std::string& value, long long& result) {
            if (value.empty()) return false;
            std::size_t used = 0;
            try {
                result = std::stoll(value, &used);
            } catch (...) { return false; }
            return used == value.size();
        }

        static bool parse_price(const std::string& value, long long& cents) {
            if (value.empty()) return false;
            std::size_t dot = value.find('.');
            std::string whole = dot == std::string::npos ? value : value.substr(0, dot);
            std::string fraction = dot == std::string::npos ? "" : value.substr(dot + 1);
            if (whole.empty() || (dot != std::string::npos && (fraction.empty() || fraction.size() > 2))) return false;
            for (char c : whole) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
            for (char c : fraction) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
            long long dollars = 0;
            if (!parse_integer(whole, dollars) || dollars < 0) return false;
            int cents_part = 0;
            if (fraction.size() == 1) cents_part = (fraction[0] - '0') * 10;
            if (fraction.size() == 2) cents_part = (fraction[0] - '0') * 10 + fraction[1] - '0';
            if (dollars > (std::numeric_limits<long long>::max() - cents_part) / 100) return false;
            cents = dollars * 100 + cents_part;
            return true;
        }

        static std::string price_string(long long cents) {
            std::ostringstream out;
            out << cents / 100 << '.' << std::setfill('0') << std::setw(2) << cents % 100;
            return out.str();
        }

        UserRecord& user_record(const std::string& user) {
            auto it = users_.find(user);
            if (it == users_.end())
                it = users_.emplace(user, std::make_unique<UserRecord>()).first;
            return *it->second;
        }

        void emit(const std::string& line) const {
            if (!quiet_) std::cout << line << '\n';
        }

        void add_history(const std::string& user, const std::string& line) {
            user_record(user).history.push_back(time_string(now_) + " " + line);
        }

        void deliver(const std::string& user, const std::string& topic,
                    const std::string& message, long long delivery_time) {
            Alert alert{delivery_time, user, topic, message};
            UserRecord& record = user_record(user);
            record.inbox.push_back(alert);
            while (record.inbox.size() > inbox_limit_) record.inbox.pop_front();
            ++alerts_;
            add_history(user, "ALERT " + topic + " " + message);
            emit("ALERT " + time_string(delivery_time) + " " + user + " " + topic + " " + message);
        }

        bool valid_topic(const std::string& topic) const {
            return !topic.empty() && topic.front() != '/' && topic.back() != '/' &&
                topic.find("//") == std::string::npos;
        }

        static std::size_t topic_depth(const std::string& topic) {
            return 1 + static_cast<std::size_t>(std::count(topic.begin(), topic.end(), '/'));
        }

        void schedule(Subscription& sub, long long due) {
            sub.next_due = due;
            ++sub.generation;
            scheduled_.insert(due, ScheduledRef{sub.id, sub.generation});
        }

        void remove_subscription(std::uint64_t id) {
            auto it = subscriptions_.find(id);
            if (it == subscriptions_.end()) return;
            Subscription& sub = it->second;
            subscriptions_by_topic_.erase(sub.topic, id);
            if (sub.mode == Mode::Below) {
                price_thresholds_.erase(PriceKey{sub.topic, sub.threshold}, id);
            } else if (sub.mode == Mode::Daily || sub.mode == Mode::Interval) {
                scheduled_.erase(sub.next_due, ScheduledRef{sub.id, sub.generation});
            }
            subscriptions_.erase(it);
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

        static std::vector<std::string> split_words(const std::string& line) {
            std::istringstream input(line);
            std::vector<std::string> words;
            std::string word;
            while (input >> word) words.push_back(word);
            return words;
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
    };

}
