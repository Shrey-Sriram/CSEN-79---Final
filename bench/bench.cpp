#include <algorithm>
#include <cctype>
#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "kit/bench.h"
#include "team6/AlertService.h"
#include "team6/Impls.h"
#include "team6/Parser.h"

namespace {

struct Options {
    std::string input_path;
    std::string workload = "custom";
    std::string team = "team6";
    std::string output_path = "results/results.csv";
    std::string implementation = "both";
    std::size_t inbox_limit = 10;
    int runs = 5;
    bool help = false;
    bool m1 = false;           // per-command-type counter averages and maxima
    bool m5 = false;           // bytes per stored element
    bool output_set = false;   // --output given explicitly
};

void print_usage(std::ostream& out) {
    out << "Usage: bench <input-file> [options]\n"
           "Options:\n"
           "  --workload W1|W2|W3|custom  Workload label for the CSV (default: custom)\n"
           "  --impl both|all|main|stl|stl_list|stl_topics|stl_price\n"
           "                               both=whole-app endpoints; all=also each one-structure STL swap\n"
           "  --runs N                    Timed runs (default: 5)\n"
           "  --inbox K                   Inbox capacity (default: 10)\n"
           "  --team NAME                 Team label for the CSV (default: team6)\n"
           "  --output PATH               CSV output (default: results/results.csv;\n"
           "                              results/m1.csv with --m1, results/m5.csv with --m5)\n"
           "  --m1                        M1: average and max comparisons/visits per command\n"
           "                              type (one untimed replay; needs counters ON)\n"
           "  --m5                        M5: bytes per stored element (no input file needed)\n"
           "  --help                      Show this help\n"
           "Timed replays parse every command before the clock starts.\n";
}

std::uint64_t parse_positive(const std::string& text, const char* option) {
    if (text.empty() || text.front() == '-')
        throw std::invalid_argument(std::string("invalid value for ") + option);

    std::size_t used = 0;
    unsigned long long value = 0;
    try {
        value = std::stoull(text, &used);
    } catch (...) {
        throw std::invalid_argument(std::string("invalid value for ") + option);
    }
    if (used != text.size() || value == 0)
        throw std::invalid_argument(std::string("invalid value for ") + option);
    return static_cast<std::uint64_t>(value);
}

Options parse_options(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next_value = [&](const char* option) -> std::string {
            if (i + 1 >= argc)
                throw std::invalid_argument(std::string("missing value for ") + option);
            return argv[++i];
        };

        if (arg == "--help" || arg == "-h") {
            options.help = true;
        } else if (arg == "--workload") {
            options.workload = next_value("--workload");
        } else if (arg == "--impl") {
            options.implementation = next_value("--impl");
        } else if (arg.rfind("--impl=", 0) == 0) {
            options.implementation = arg.substr(7);
        } else if (arg == "--runs") {
            const auto value = parse_positive(next_value("--runs"), "--runs");
            if (value > static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
                throw std::invalid_argument("--runs is too large");
            options.runs = static_cast<int>(value);
        } else if (arg == "--inbox") {
            options.inbox_limit = static_cast<std::size_t>(
                parse_positive(next_value("--inbox"), "--inbox"));
        } else if (arg == "--team") {
            options.team = next_value("--team");
        } else if (arg == "--output") {
            options.output_path = next_value("--output");
            options.output_set = true;
        } else if (arg == "--m1") {
            options.m1 = true;
        } else if (arg == "--m5") {
            options.m5 = true;
        } else if (!arg.empty() && arg.front() == '-') {
            throw std::invalid_argument("unknown option: " + arg);
        } else if (options.input_path.empty()) {
            options.input_path = arg;
        } else {
            throw std::invalid_argument("only one input file may be specified");
        }
    }

    if (options.m1 && options.m5)
        throw std::invalid_argument("choose either --m1 or --m5, not both");
    if (!options.help && !options.m5 && options.input_path.empty())
        throw std::invalid_argument("an input workload file is required");
    if (!options.output_set) {
        if (options.m1) options.output_path = "results/m1.csv";
        if (options.m5) options.output_path = "results/m5.csv";
    }
    if (options.implementation != "both" &&
        options.implementation != "all" &&
        options.implementation != "main" &&
        options.implementation != "stl" &&
        options.implementation != "stl_list" &&
        options.implementation != "stl_topics" &&
        options.implementation != "stl_price")
        throw std::invalid_argument(
            "--impl must be both, all, main, stl, stl_list, stl_topics, or stl_price");
    return options;
}

bool is_replay_command(const std::string& line) {
    const std::size_t first = line.find_first_not_of(" \t\r\n");
    if (first == std::string::npos || line[first] == '#')
        return false;

    // STATS has no effect on application state and prints even in quiet mode.
    // Remove it from the timed replay; counters are collected after each run.
    return team6::parse(line).type != team6::Cmd::Stats;
}

kit::Counters counters_from_stats(const std::string& output) {
    kit::Counters total;
    std::istringstream input(output);
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream fields(line);
        std::string prefix;
        std::string label;
        fields >> prefix >> label;
        if (prefix != "STATS" ||
            (label != "sub_list" && label != "topics" && label != "price_index"))
            continue;

        std::string field;
        while (fields >> field) {
            const std::size_t equal = field.find('=');
            if (equal == std::string::npos)
                continue;

            const std::string name = field.substr(0, equal);
            const std::string value_text = field.substr(equal + 1);
            std::size_t used = 0;
            std::uint64_t value = 0;
            try {
                value = std::stoull(value_text, &used);
            } catch (...) {
                continue;
            }
            if (used != value_text.size())
                continue;

            const std::string metric = label + "_" + name;
            total.extra[metric] += value;
            if (name == "comparisons") total.comparisons += value;
            else if (name == "visits") total.visits += value;
            else if (name == "allocations") total.allocations += value;
            else if (name == "moves") total.moves += value;
        }
    }
    return total;
}

kit::Counters average_counters(const kit::Counters& total, int runs) {
    kit::Counters average;
    const std::uint64_t divisor = static_cast<std::uint64_t>(runs);
    average.comparisons = total.comparisons / divisor;
    average.visits = total.visits / divisor;
    average.allocations = total.allocations / divisor;
    average.moves = total.moves / divisor;
    for (const auto& item : total.extra)
        average.extra[item.first] = item.second / divisor;
    return average;
}

template <class Impl>
kit::BenchRow benchmark_impl(const Options& options,
                             const std::vector<team6::Command>& commands,
                             std::uint64_t command_count,
                             std::uint64_t subscription_count,
                             std::uint64_t event_count,
                             const std::string& implementation) {
    std::unique_ptr<team6::AlertService<Impl>> service;
    std::ostringstream output;
    kit::Counters counters_total;

    auto setup = [&]() {
        output.str(std::string{});
        output.clear();
        service = std::make_unique<team6::AlertService<Impl>>(
            output, true, options.inbox_limit);
    };
    auto body = [&]() {  // commands were parsed before timing; only execution is timed
        for (const team6::Command& command : commands)
            service->execute(command);
    };
    auto after = [&]() {
        service->print_stats();
        counters_total += counters_from_stats(output.str());
    };

    const double median = kit::median_ns(options.runs, setup, body, after);
    kit::Counters counters = average_counters(counters_total, options.runs);
    counters.extra["input_subscriptions"] = subscription_count;
    counters.extra["input_events"] = event_count;
    return kit::BenchRow{
        options.team,
        "alerts",
        options.workload,
        implementation,
        command_count,
        "replay",
        options.runs,
        median,
        counters
    };
}

// ---------- M1: average and maximum work per command type ----------

const char* command_name(team6::Cmd type) {
    switch (type) {
        case team6::Cmd::Sub: return "SUB";
        case team6::Cmd::Unsub: return "UNSUB";
        case team6::Cmd::Pub: return "PUB";
        case team6::Cmd::Price: return "PRICE";
        case team6::Cmd::Tick: return "TICK";
        case team6::Cmd::Inbox: return "INBOX";
        case team6::Cmd::History: return "HISTORY";
        case team6::Cmd::Stats: return "STATS";
        case team6::Cmd::Skip: return "SKIP";
        case team6::Cmd::Unknown: return "UNKNOWN";
        case team6::Cmd::Bad: return "BAD";
    }
    return "OTHER";
}

// Running sums and maxima of one structure's work for one command type
struct M1Stats {
    std::uint64_t count = 0;
    std::uint64_t comparisons_sum = 0;
    std::uint64_t comparisons_max = 0;
    std::uint64_t visits_sum = 0;
    std::uint64_t visits_max = 0;

    void add(std::uint64_t comparisons, std::uint64_t visits) {
        ++count;
        comparisons_sum += comparisons;
        visits_sum += visits;
        comparisons_max = std::max(comparisons_max, comparisons);
        visits_max = std::max(visits_max, visits);
    }
};

// Replays every command once (untimed) and records, per command type and per
// structure, how many comparisons and visits that one command caused
template <class Impl>
void m1_impl(const Options& options, const std::vector<team6::Command>& commands,
             const std::string& implementation, std::ofstream& csv) {
    std::ostringstream output;
    team6::AlertService<Impl> service(output, true, options.inbox_limit);

    const char* labels[] = {"sub_list", "topics", "price_index", "total"};
    std::map<std::string, std::map<std::string, M1Stats>> stats; // command -> structure -> stats

    kit::Counters before[3];
    service.collect_counters(before[0], before[1], before[2]);
    for (const team6::Command& command : commands) {
        service.execute(command);

        kit::Counters after[3];
        service.collect_counters(after[0], after[1], after[2]);
        std::uint64_t total_comparisons = 0;
        std::uint64_t total_visits = 0;
        auto& per_structure = stats[command_name(command.type)];
        for (int s = 0; s < 3; ++s) {
            const std::uint64_t comparisons = after[s].comparisons - before[s].comparisons;
            const std::uint64_t visits = after[s].visits - before[s].visits;
            per_structure[labels[s]].add(comparisons, visits);
            total_comparisons += comparisons;
            total_visits += visits;
            before[s] = after[s];
        }
        per_structure["total"].add(total_comparisons, total_visits);
    }

    for (const auto& [command, per_structure] : stats) {
        for (const char* label : labels) {
            const M1Stats& s = per_structure.at(label);
            const double count = static_cast<double>(s.count);
            csv << options.team << ',' << options.workload << ',' << implementation << ','
                << command << ',' << label << ',' << s.count << ','
                << static_cast<double>(s.comparisons_sum) / count << ',' << s.comparisons_max << ','
                << static_cast<double>(s.visits_sum) / count << ',' << s.visits_max << '\n';
        }
        const M1Stats& total = per_structure.at("total");
        std::cout << implementation << ' ' << command << ": " << total.count
                  << " commands, avg comparisons "
                  << static_cast<double>(total.comparisons_sum) / static_cast<double>(total.count)
                  << " (max " << total.comparisons_max << "), avg visits "
                  << static_cast<double>(total.visits_sum) / static_cast<double>(total.count)
                  << " (max " << total.visits_max << ")\n";
    }
}

// Opens the CSV for appending and writes the header if the file is new or empty
std::ofstream open_csv(const std::string& path, const char* header) {
    bool empty = true;
    {
        std::ifstream existing(path);
        empty = !existing || existing.peek() == std::ifstream::traits_type::eof();
    }
    std::ofstream csv(path, std::ios::app);
    if (!csv)
        throw std::runtime_error("cannot open " + path);
    if (empty)
        csv << header << '\n';
    return csv;
}

// ---------- M5: bytes per stored element ----------

// Layouts of the standard library's nodes (libc++ and libstdc++ use the same
// fields), so sizeof gives this compiler's real node size for each alternative
template <class T>
struct StdListNode { void* prev; void* next; T value; };
template <class K, class V>
struct StdMapNode { void* left; void* right; void* parent; bool is_black; std::pair<const K, V> value; };
template <class K, class V>
struct StdHashNode { void* next; std::size_t hash; std::pair<const K, V> value; };

// malloc hands out blocks in 16-byte steps on 64-bit systems
std::size_t heap_block(std::size_t bytes) { return bytes == 0 ? 0 : (bytes + 15) / 16 * 16; }

struct M5Row {
    std::string structure, implementation, element;
    std::size_t node_bytes, extra_bytes;
    std::string notes;
};

void write_m5(const Options& options) {
    using team6::SubId;
    using team6::PriceKey;
    using MainList = team6::DList<SubId>;
    using StlList = team6::StlList<SubId>;

    const std::vector<M5Row> rows = {
        {"sub_list", "main", "subscriber id", MainList::node_bytes(), 0,
         "DList node: id + prev + next. Each topic's list object adds "
             + std::to_string(sizeof(MainList)) + " bytes (head/tail/size + its own counters)"},
        {"sub_list", "stl", "subscriber id", sizeof(StdListNode<SubId>), 0,
         "std::list node: prev + next + id. Each topic's list object adds "
             + std::to_string(sizeof(std::list<SubId>)) + " bytes (counters are static, shared)"},
        {"topics", "main", "topic node", team6::TopicTrie<MainList>::node_bytes(),
         heap_block(sizeof(MainList)),
         "Trie node: segment string + parent/child/sibling links + payload vector; "
             "extra = the vector's heap block holding one DList. Segments up to 15 chars stay inline"},
        {"topics", "stl", "topic entry", sizeof(StdHashNode<std::string, StlList>), sizeof(void*),
         "Hash node: next + cached hash + full-path key + StlList; extra = one bucket pointer "
             "(load factor about 1). Full paths longer than the inline string limit add a heap block"},
        {"price_index", "main", "threshold", team6::AvlTree<PriceKey, SubId>::node_bytes(),
         heap_block(sizeof(SubId)),
         "AVL node: PriceKey + values vector + left/right + height; extra = the vector's heap "
             "block holding one id"},
        {"price_index", "stl", "threshold", sizeof(StdMapNode<PriceKey, SubId>), 0,
         "std::map (red-black) node: left/right/parent + color + PriceKey + id"},
    };

    std::ofstream csv = open_csv(options.output_path,
        "structure,impl,element,node_bytes,extra_bytes,bytes_per_element,bytes_at_100k,notes");
    for (const M5Row& row : rows) {
        const std::size_t per_element = row.node_bytes + row.extra_bytes;
        csv << row.structure << ',' << row.implementation << ',' << row.element << ','
            << row.node_bytes << ',' << row.extra_bytes << ',' << per_element << ','
            << per_element * 100000 << ",\"" << row.notes << "\"\n";
        std::cout << row.structure << ' ' << row.implementation << ": " << per_element
                  << " bytes per " << row.element << " (node " << row.node_bytes
                  << " + extra " << row.extra_bytes << ")\n";
    }
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        const Options options = parse_options(argc, argv);
        if (options.help) {
            print_usage(std::cout);
            return 0;
        }

        if (options.m5) {
            write_m5(options);
            return 0;
        }

        // Read AND parse the workload before any timed replay, so the clock
        // measures only command execution.
        const std::vector<std::string> input_lines = kit::read_lines(options.input_path);
        std::vector<team6::Command> commands;
        commands.reserve(input_lines.size());
        for (const std::string& line : input_lines) {
            if (is_replay_command(line))
                commands.push_back(team6::parse(line));
        }
        std::uint64_t subscription_count = 0;
        for (const team6::Command& command : commands)
            if (command.type == team6::Cmd::Sub)
                ++subscription_count;
        const std::uint64_t event_count = commands.size() - subscription_count;

        if (options.m1) {
            if (!KIT_COUNTERS_ENABLED)
                throw std::runtime_error("--m1 needs a build with counters ON");
            std::ofstream csv = open_csv(options.output_path,
                "team,workload,impl,command,structure,count,avg_comparisons,max_comparisons,"
                "avg_visits,max_visits");
            const std::string& which = options.implementation;
            if (which == "both" || which == "all" || which == "main")
                m1_impl<team6::MainImpl>(options, commands, "main", csv);
            if (which == "both" || which == "all" || which == "stl")
                m1_impl<team6::StlImpl>(options, commands, "stl", csv);
            if (which == "all" || which == "stl_list")
                m1_impl<team6::StlListImpl>(options, commands, "stl_list", csv);
            if (which == "all" || which == "stl_topics")
                m1_impl<team6::StlTopicsImpl>(options, commands, "stl_topics", csv);
            if (which == "all" || which == "stl_price")
                m1_impl<team6::StlPriceImpl>(options, commands, "stl_price", csv);
            return 0;
        }

        kit::CsvWriter csv(options.output_path);
        auto record = [&](const kit::BenchRow& row) {
            csv.row(row);
            const double ns_per_command = row.n == 0
                ? 0.0 : row.median_ns / static_cast<double>(row.n);
            std::cout << row.impl << ": " << row.n << " commands, median "
                      << row.median_ns << " ns (" << ns_per_command
                      << " ns/command)\n";
        };

        if (options.implementation == "both" || options.implementation == "all" ||
            options.implementation == "main") {
            const auto row = benchmark_impl<team6::MainImpl>(
                options, commands, commands.size(), subscription_count,
                event_count, "main");
            record(row);
        }
        if (options.implementation == "both" || options.implementation == "all" ||
            options.implementation == "stl") {
            const auto row = benchmark_impl<team6::StlImpl>(
                options, commands, commands.size(), subscription_count,
                event_count, "stl");
            record(row);
        }
        if (options.implementation == "all" || options.implementation == "stl_list") {
            const auto row = benchmark_impl<team6::StlListImpl>(
                options, commands, commands.size(), subscription_count,
                event_count, "stl_list");
            record(row);
        }
        if (options.implementation == "all" || options.implementation == "stl_topics") {
            const auto row = benchmark_impl<team6::StlTopicsImpl>(
                options, commands, commands.size(), subscription_count,
                event_count, "stl_topics");
            record(row);
        }
        if (options.implementation == "all" || options.implementation == "stl_price") {
            const auto row = benchmark_impl<team6::StlPriceImpl>(
                options, commands, commands.size(), subscription_count,
                event_count, "stl_price");
            record(row);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "bench: " << error.what() << '\n';
        print_usage(std::cerr);
        return 1;
    }
}
