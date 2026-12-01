#pragma once

#include <algorithm>
#include <climits>
#include <cstdint>
#include <iostream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
#include <functional>
#include <queue>

#include "team6/Impls.h"
#include "team6/Parser.h"
#include "team6/RingBuffer.h"
#include "kit/counters.h"

namespace team6 {

    template <class Impl>
    class AlertService {
    public:
        AlertService(std::ostream& out, bool quiet, std::size_t inbox_k)
            : out_(out), quiet_(quiet), k_(inbox_k) {
            // STL wrappers keep counters per template specialization, so reset
            // them for each fresh service run. Hand-built structures own their
            // counters per instance and start at zero naturally.
            using SubList = typename Impl::SubList;
            using Topics = typename Impl::Topics;
            using PriceIndex = typename Impl::PriceIndex;
            if constexpr (std::is_same_v<SubList, StlList<SubId>>)
                SubList::reset_stats();
            if constexpr (std::is_same_v<Topics, StlTrie<SubList>>)
                Topics::reset_stats();
            if constexpr (std::is_same_v<PriceIndex, StlMap<PriceKey, SubId>>)
                PriceIndex::reset_stats();
        }

        // Parses one line and runs it
        void execute(const std::string& line) { execute(parse(line)); }

        // Runs one already-parsed command (the benchmark parses before starting the clock)
        void execute(const Command& cmd) {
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

            kit::Counters list_stats;
            kit::Counters topic_stats;
            kit::Counters price_stats;
            collect_counters(list_stats, topic_stats, price_stats);

            print_counter_stats("sub_list", list_stats);
            print_counter_stats("topics", topic_stats);
            print_counter_stats("price_index", price_stats);

            kit::Counters inbox_stats; // RingBuffer inboxes, summed over users
            for (const auto& entry : users_)
                inbox_stats += entry.second.inbox.stats();
            print_counter_stats("inbox", inbox_stats);
        }

        // Current totals of each structure's counters (used by STATS and the M1 benchmark)
        void collect_counters(kit::Counters& list_stats, kit::Counters& topic_stats,
                              kit::Counters& price_stats) {
            using SubList = typename Impl::SubList;
            using Topics = typename Impl::Topics;
            using PriceIndex = typename Impl::PriceIndex;
            if constexpr (std::is_same_v<SubList, StlList<SubId>>)
                list_stats = SubList::stats();
            else
                trie_.for_each_payload([&](const SubList& list) {
                    list_stats += list.stats();
                });

            if constexpr (std::is_same_v<Topics, StlTrie<SubList>>)
                topic_stats = Topics::stats();
            else
                topic_stats = trie_.stats();

            if constexpr (std::is_same_v<PriceIndex, StlMap<PriceKey, SubId>>)
                price_stats = PriceIndex::stats();
            else
                for (const auto& entry : items_)
                    price_stats += entry.second.index.stats();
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
            RingBuffer<std::string> inbox; // Last k_ ALERT lines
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

        void print_counter_stats(const char* name,
                                 const kit::Counters& counters) const {
            out_ << "STATS " << name
                 << " comparisons=" << counters.comparisons
                 << " visits=" << counters.visits
                 << " allocations=" << counters.allocations
                 << " moves=" << counters.moves;
            for (const auto& item : counters.extra)
                out_ << ' ' << item.first << '=' << item.second;
            out_ << '\n';
        }

        // Returns the user, creating them with an inbox of size k_ if new
        User& get_user(const std::string& name) {
            return users_.try_emplace(name, k_).first->second;
        }

        // Sends one alert: prints it and saves it in the inbox and history
        void deliver(const std::string& user, const std::string& topic,
                     const std::string& message, long long time) {
            User& u = get_user(user);
            std::string line = "ALERT " + format_time(time) + " " + user + " " 
                               + topic + " " + message;
            print_line(line);
            u.inbox.push(line);
            u.history.push_back(format_time(time) + " ALERT " + topic + " " + message);
        }

        // SUB <user> <topic> [...]
        void command_sub(const Command& cmd) {
            User& user = get_user(cmd.user);

            // Same exact topic twice is an error (not a replace)
            if (user.subs.count(cmd.topic)) {
                print_line("ERROR already subscribed " + cmd.user + " " + cmd.topic);
                return;
            }

            SubId id = next_id_++;
            Subscription sub;
            sub.id = id;
            sub.user = cmd.user;
            sub.topic = cmd.topic;
            sub.options_text = cmd.options_text;
            sub.delivery = cmd.delivery;

            switch (cmd.delivery) {
                case Delivery::Now:
                    break;
                case Delivery::Below:
                    sub.threshold = cmd.price;
                    break;
                case Delivery::At: { // Braces needed because a variable is declared inside
                    sub.period = 1440;
                    long long due = (now_ / 1440) * 1440 + cmd.time_of_day; // Today at HH:MM
                    if (due <= now_) due += 1440; // Strictly after now
                    sub.next_due = due;
                    break;
                }
                case Delivery::Every:
                    sub.period = static_cast<long long>(cmd.period_hours) * 60;
                    sub.next_due = now_ + sub.period;
                    break;
            }

            // Price subs go in the item's price index; the others go in the topic trie
            if (sub.delivery == Delivery::Below)
                items_[cmd.topic].index.insert(PriceKey{-sub.threshold, id}, id);
            else
                sub.handle = trie_.get_or_create(cmd.topic).push_back(id);
            
            if (sub.delivery == Delivery::At || sub.delivery == Delivery::Every)
                schedule_.push({sub.next_due, id});

            user.subs[cmd.topic] = id;
            subscriptions_[id] = sub;

            std::string record = format_time(now_) + " SUB " + cmd.topic;
            if (!cmd.options_text.empty()) record += " " + cmd.options_text;
            user.history.push_back(record);
            print_line("OK SUB " + cmd.user + " " + cmd.topic);
        }

        void command_unsub(const Command& cmd) {
            auto user_it = users_.find(cmd.user);
            if (user_it == users_.end() || !user_it->second.subs.count(cmd.topic)) {
                print_line("ERROR not subscribed " + cmd.user + " " + cmd.topic);
                return;
            }

            User& user = user_it->second;
            SubId id = user.subs[cmd.topic];
            Subscription& sub = subscriptions_[id];

            if (sub.delivery == Delivery::Below)
                items_[cmd.topic].index.erase(PriceKey{-sub.threshold, id});
            else
                trie_.get_or_create(cmd.topic).erase(sub.handle); // O(1) thanks to handle

            // Its heap entry stays behind; TICK skips it because the id is gone (lazy deletion)
            subscriptions_.erase(id); // Sub is invalid after this line!
            user.subs.erase(cmd.topic);

            user.history.push_back(format_time(now_) + " UNSUB " + cmd.topic);
            print_line("OK UNSUB " + cmd.user + " " + cmd.topic);
        }

        // PUB <topic> <message>
        void command_pub(const Command& cmd) {
            // Store the publication once; held subscriptions keep only its index
            publications_.push_back({cmd.topic, cmd.message});
            std::size_t index = publications_.size() - 1;
            
            std::unordered_map<std::string, std::pair<int, SubId>> best; // User ->(depth, id)
            trie_.for_each_on_path(cmd.topic, [&](int depth, auto& list) {
                list.for_each([&](SubId id) {
                    const std::string& user = subscriptions_[id].user;
                    auto it = best.find(user);
                    if (it == best.end() || depth > it->second.first)
                        best[user] = {depth, id};
                });
            });

            // Deliver in creation order
            std::vector<SubId> winners;
            for (const auto& entry : best) winners.push_back(entry.second.second);
            std::sort(winners.begin(), winners.end());

            for (SubId id : winners) {
                Subscription& sub = subscriptions_[id];
                if (sub.delivery == Delivery::Now)
                    deliver(sub.user, cmd.topic, cmd.message, now_);
                else
                    sub.held.push_back(index); // At/Every: wait for TICK
            }
        }

        // PRICE <item> <price>
        void command_price(const Command& cmd) {
            ItemPrice& item = items_[cmd.topic]; // Topic holds the item name

            // Thresholds t with new < t <= previous. Keys store -t, so the range is flipped
            PriceKey low = item.seen ? PriceKey{-item.last, 0} : PriceKey{LLONG_MIN, 0};
            PriceKey high{-(cmd.price + 1), UINT64_MAX};

            // Already in order: highest threshold first, then creation order
            std::vector<SubId> hits;
            item.index.for_each_in_range(low, high, [&](const PriceKey& key, SubId id) {
                (void)key;
                hits.push_back(id);
            });

            for (SubId id : hits) {
                const Subscription& sub = subscriptions_[id];
                deliver(sub.user, cmd.topic,
                        "price " + format_price(cmd.price) + " below " + format_price(sub.threshold),
                        now_);
            }

            // Always remember the new price, even if nobody was alerted
            item.last = cmd.price;
            item.seen = true;
        }

        void command_tick(const Command& cmd) {
            long long target = now_ + cmd.tick;

            // Fire every delivery due by target (soonest first)
            while (!schedule_.empty() && schedule_.top().first <= target) {
                long long due = schedule_.top().first;
                SubId id = schedule_.top().second;
                schedule_.pop();

                auto it = subscriptions_.find(id);
                if (it == subscriptions_.end()) continue; // Unsubscribed
                Subscription& sub = it->second;
                if (sub.next_due != due) continue; // Stale entry

                now_ = due;
                for (std::size_t index : sub.held)
                    deliver(sub.user, publications_[index].topic,
                             publications_[index].message, due);
                sub.held.clear();

                sub.next_due += sub.period; // Next firing
                schedule_.push({sub.next_due, id});
            }

            now_ = target;
            print_line("TIME " + format_time(now_));
        }

        // INBOX <user> [n]
        void command_inbox(const Command& cmd) {
            auto it = users_.find(cmd.user);
            if (it != users_.end()) {
                const RingBuffer<std::string>& inbox = it->second.inbox;
                std::size_t count = k_;
                if (cmd.n != -1 && static_cast<std::size_t>(cmd.n) < k_)
                    count = static_cast<std::size_t>(cmd.n);
                std::size_t start = inbox.size() > count ? inbox.size() - count : 0;
                for (std::size_t i = start; i < inbox.size(); ++i)
                    print_line(inbox.at_oldest(i));
            }
            print_line("END");
        }

        // HISTORY <user> [n]
        void command_history(const Command& cmd) {
            auto it = users_.find(cmd.user);
            if (it != users_.end()) {
                const std::vector<std::string>& history = it->second.history;
                std::size_t count = history.size(); // No n means everything
                if (cmd.n != -1 && static_cast<std::size_t>(cmd.n) < count) 
                    count = static_cast<std::size_t>(cmd.n);
                for (std::size_t i = history.size() - count; i < history.size(); ++i)
                    print_line(history[i]);
            }
            print_line("END");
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
