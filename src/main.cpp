#include <cstddef>
#include <fstream>
#include <iostream>
#include <string>

#include "team6/Impls.h"
#include "team6/Parser.h"
#include "team6/AlertService.h"

namespace { // Unnamed namespace makes it private to this file

    // Largest inbox size accepted; every user's inbox allocates K slots up front
    constexpr long long max_inbox = 1000000;

    // Prints how to run the app to standard error
    void print_usage() {
        std::cerr << "Usage: app [--quiet] [--inbox K] [--impl=main|stl] [file]\n";
    }

    // Reads every line of input and runs it on an AlertService using Impl's structures
    template <class Impl>
    int run(std::istream& input, bool quiet, std::size_t inbox_k) {
        team6::AlertService<Impl> service(std::cout, quiet, inbox_k); // Creates AlertService instance
        
        std::string line;
        while (std::getline(input, line))
            service.execute(line); // Executes every line of input using AlertService

        return 0;
    }

} // namespace

int main(int argc, char* argv[]) {
    bool quiet = false;
    std::size_t inbox_k = 10;
    std::string implementation = "main";
    std::string input_path;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];

        if (arg == "--quiet") {
            quiet = true;
        } else if (arg == "--inbox") {
            if (i + 1 >= argc) { // Nothing after --inbox
                print_usage();
                return 1;
            }

            long long parsed_limit = 0;
            if (!team6::parse_uint(argv[i + 1], parsed_limit) || parsed_limit == 0 ||
                parsed_limit > max_inbox) { // K must be 1 to max_inbox
                print_usage();
                return 1;
            }
            inbox_k = static_cast<std::size_t>(parsed_limit);
            ++i;
        } else if (arg.rfind("--impl=", 0) == 0) { // Argument starts with --impl=
            implementation = arg.substr(7); // Rest of the argument after =
            if (implementation != "main" && implementation != "stl") {
                print_usage();
                return 1;
            }
        } else if (!arg.empty() && arg[0] == '-') { // Unknown flag
            print_usage();
            return 1;
        } else if (input_path.empty()) { // A file was given
            input_path = arg;
        } else { // A second file
            print_usage();
            return 1;
        }
    }

    // Reads from the given file, else standard input
    std::ifstream input_file;
    std::istream* input = &std::cin;
    if (!input_path.empty()) {
        input_file.open(input_path);
        if (!input_file) {
            std::cerr << "Cannot open " << input_path << '\n';
            return 1;
        }
        input = &input_file;
    }

    if (implementation == "stl")
        return run<team6::StlImpl>(*input, quiet, inbox_k);
    else
        return run<team6::MainImpl>(*input, quiet, inbox_k);
}
