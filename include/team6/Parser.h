#pragma once // Only one line instead of #ifndef/#define/#endif

#include <string>
#include <vector>
#include <cstddef> // std::size_t
#include <cctype>

namespace team6 {

    enum class Cmd {
        Sub, 
        Unsub,
        Pub,
        Price,
        Tick,
        Inbox,
        History,
        Stats,
        Unknown,
        Bad,
        Skip
    };

    enum class Delivery {
        Now,
        At,
        Every,
        Below
    };

    struct Command {
        Cmd type = Cmd::Bad;
        std::string user, topic, message;
        std::string options_text; // SUB options exactly as typed for history
        Delivery delivery = Delivery::Now;
        long long price = 0; // Cents below threshold or PRICE value
        int time_of_day = 0; // HH:MM as minutes after midnight
        int period_hours = 0; // Every H
        long long tick = 0; // TICK minutes
        long long n = -1; // INBOX/HISTORY count with -1 meaning not given
    };

    // 50.10 -> 5010. False if invalid
    inline bool parse_price(const std::string &str, long long &out) {
        if (str == "" || str.size() > 12) // Checks for empty string or too many digits
            return false;

        bool seen_dot = false;
        long long after_dot = 0;
        long long dollars = 0;
        long long cents = 0;
        for (std::size_t i = 0; i < str.size(); ++i) {
            if (seen_dot == true) {
                if (str[i] == '.')
                    return false;

                ++after_dot;
            }

            if (str[i] == '.') {
                if (i == 0)
                    return false;

                seen_dot = true;
                continue;
            }
            else if (str[i] >= '0' && str[i] <= '9') {
                long long digit = str[i] - '0';
                if (seen_dot)
                    cents = cents * 10 + digit;
                else // Haven't seen dot
                    dollars = dollars * 10 + digit;
            }
            else {
                return false;
            }
        }

        if (seen_dot && (after_dot == 0 || after_dot > 2))
            return false;
        else if (after_dot == 1)
            out = dollars * 100 + cents * 10;
        else
            out = dollars * 100 + cents;
        return true;
    }

    inline bool parse_uint(const std::string& str, long long& out) {
        if (str.empty() || str.size() > 9) // Checks for empty string or too many digits
            return false;

        long long value = 0;
        for (std::size_t i = 0; i < str.size(); ++i) {
            if (str[i] >= '0' && str[i] <= '9')
                value = value * 10 + (str[i] - '0');
            else
                return false; // Not a valid integer
        }

        out = value;
        return true;
    }

    // 57900 -> 579.00
    inline std::string format_price(long long cents) {
        long long dollars = cents / 100;
        cents %= 100; // Cents leftover after the dollar

        return std::to_string(dollars) + "." + (cents < 10 ? "0" : "") + std::to_string(cents);
    }

    // minute 1500 -> D1 01:00
    inline std::string format_time(long long minutes) {
        long long days = minutes / 1440;
        minutes %= 1440; // Minutes leftover after the day
        long long hours = minutes / 60;
        minutes %= 60; // Minutes leftover after the hour

        return "D" + std::to_string(days) + " " + (hours < 10 ? "0" : "") + std::to_string(hours) + ":" + (minutes < 10 ? "0" : "") + std::to_string(minutes);
    }

    inline std::vector<std::string> split_words(const std::string& line) {
        std::vector<std::string> words = {};
        std::string current = "";

        for (std::size_t i = 0; i < line.size(); ++i) {
            if (line[i] == ' ') {
                if (current != "") {
                    words.push_back(current); // Add the current word to the list
                    current = ""; // Empty for next word
                }
            }
            else {
                current += line[i];
            }
        }

        if (current != "") // Last word
            words.push_back(current); // Add to the list

        return words;
    }

    inline bool valid_topic(const std::string& topic) {
        if (topic == "" || topic.front() == '/' || topic.back() == '/' || topic.find("//") != std::string::npos)
            return false;

        // A topic is a single command word; whitespace belongs between
        // command arguments, not inside a topic path.
        for (unsigned char ch : topic) {
            if (std::isspace(ch))
                return false;
        }

        return true;
    }

    inline Command parse(const std::string& line) {
        Command cmd;

        std::string text = line; // Line is const. Text will be cleaned up version
        if (!text.empty() && text.back() == '\r') {
            text.pop_back();
        }

        // Split into words before checking for skip
        std::vector<std::string> words = split_words(text);
        if (words.empty() || text[0] == '#') { // Blank line or comment
            cmd.type = Cmd::Skip;
            return cmd;
        }

        std::string name = words[0];
        if (name == "SUB") {
            if (words.size() == 3) {
                std::string user = words[1];
                std::string topic = words[2];

                if (!valid_topic(topic))
                    return cmd;

                // Valid command with default delivery Now
                cmd.type = Cmd::Sub;
                cmd.user = user;
                cmd.topic = topic;
            }
            if (words.size() == 5) {
                std::string user = words[1];
                std::string topic = words[2];

                if (!valid_topic(topic))   
                    return cmd;

                if (words[3] == "below") {
                    if (!parse_price(words[4], cmd.price))
                        return cmd;

                    cmd.delivery = Delivery::Below;
                }
                else if (words[3] == "at") {
                    std::string time = words[4];
                    if (time.size() != 5 || time[2] != ':')
                        return cmd;

                    for (std::size_t i = 0; i <= 4; ++i) { // Valid digit checker
                        if (i == 2) // Skip colon
                            continue;

                        if (time[i] < '0' || time[i] > '9')
                            return cmd;
                    }

                    long long hours = (time[0] - '0') * 10 + (time[1] - '0');
                    long long minutes = (time[3] - '0') * 10 + (time[4] - '0');

                    if (hours >= 24 || minutes >= 60)
                        return cmd;

                    cmd.delivery = Delivery::At;
                    cmd.time_of_day = hours * 60 + minutes;
                }
                else if (words[3] == "every") {
                    long long hours = 0;
                    if (!parse_uint(words[4], hours) || hours == 0) // Positive integer
                        return cmd;

                    cmd.delivery = Delivery::Every;
                    cmd.period_hours = (int) hours;
                }
                else {
                    return cmd;
                }

                cmd.type = Cmd::Sub;
                cmd.user = user;
                cmd.topic = topic;
                cmd.options_text = words[3] + " " + words[4];
            }

            return cmd;
        }
        if (name == "UNSUB") {
            if (words.size() == 3) {
                std::string user = words[1];
                std::string topic = words[2];

                if (!valid_topic(topic)) 
                    return cmd;

                // Valid command
                cmd.type = Cmd::Unsub;
                cmd.user = user;
                cmd.topic = topic;
            }

            return cmd;
        }
        if (name == "PUB") {
            if (words.size() >= 3) {
                std::string topic = words[1];
            
                if (!valid_topic(topic))
                    return cmd;

                std::size_t pos = 0;
                while (pos < text.size() && text[pos] == ' ')
                    ++pos;
                while (pos < text.size() && text[pos] != ' ') // PUB
                    ++pos;
                while (pos < text.size() && text[pos] == ' ')
                    ++pos;
                while (pos < text.size() && text[pos] != ' ') // Topic
                    ++pos;
                while (pos < text.size() && text[pos] == ' ') // Initial whitespace
                    ++pos;
            
                cmd.type = Cmd::Pub;
                cmd.topic = topic;
                cmd.message = text.substr(pos);
            }

            return cmd;
        }
        if (name == "PRICE") {
            if (words.size() == 3) {
                std::string topic = words[1];
                std::string price = words[2];

                long long cents = 0;
                if (!valid_topic(topic) || !parse_price(price, cents))
                    return cmd;

                // Valid command
                cmd.type = Cmd::Price;
                cmd.topic = words[1];
                cmd.price = cents;
            }

            return cmd;
        }
        if (name == "TICK") {
            if (words.size() == 2) {
                std::string minutes = words[1];

                long long value = 0;
                if (!parse_uint(minutes, value))
                    return cmd;

                // Valid command
                cmd.type = Cmd::Tick;
                cmd.tick = value;
            }
            
            return cmd;
        }
        if (name == "INBOX" || name == "HISTORY") { // History same format as inbox
            Cmd type = (name == "INBOX") ? Cmd::Inbox : Cmd::History;
            
            if (words.size() == 2) {
                std::string user = words[1];

                // Valid command
                cmd.type = type;
                cmd.user = user; 
            }
            else if (words.size() == 3) {
                std::string user = words[1];
                std::string amount = words[2];

                long long value = 0;
                if (!parse_uint(amount, value) || value == 0) // Positive integer
                    return cmd;

                // Valid command
                cmd.type = type;
                cmd.user = user;
                cmd.n = value;
            }

            return cmd;
        }
        if (name == "STATS") {
            if (words.size() == 1) // Only one word STATS
                cmd.type = Cmd::Stats;

            return cmd;
        }

        // Nothing matched so command is not known
        cmd.type = Cmd::Unknown;
        return cmd;
    }

} // namespace team6
