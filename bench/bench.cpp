#include <cctype>
#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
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
           "  --output PATH               CSV output (default: results/results.csv)\n"
           "  --help                      Show this help\n";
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
        } else if (!arg.empty() && arg.front() == '-') {
            throw std::invalid_argument("unknown option: " + arg);
        } else if (options.input_path.empty()) {
            options.input_path = arg;
        } else {
            throw std::invalid_argument("only one input file may be specified");
        }
    }

    if (!options.help && options.input_path.empty())
        throw std::invalid_argument("an input workload file is required");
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
                             const std::vector<std::string>& commands,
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
    auto body = [&]() {
        for (const std::string& line : commands)
            service->execute(line);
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

} // namespace

int main(int argc, char* argv[]) {
    try {
        const Options options = parse_options(argc, argv);
        if (options.help) {
            print_usage(std::cout);
            return 0;
        }

        // Read and preprocess the workload before any timed replay.
        const std::vector<std::string> input_lines = kit::read_lines(options.input_path);
        std::vector<std::string> commands;
        commands.reserve(input_lines.size());
        for (const std::string& line : input_lines) {
            if (is_replay_command(line))
                commands.push_back(line);
        }
        std::uint64_t subscription_count = 0;
        for (const std::string& line : commands)
            if (team6::parse(line).type == team6::Cmd::Sub)
                ++subscription_count;
        const std::uint64_t event_count = commands.size() - subscription_count;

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
