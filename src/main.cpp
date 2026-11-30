#include <cstddef>
#include <fstream>
#include <iostream>
#include <string>

#include "team6/Impls.h"
#include "team6/Parser.h"
//#include "team6/AlertService.h"

namespace { // Unnamed namespace makes it private to this file

    // Prints how to run the app to standard error
    void print_usage() {
        std::cerr << "Usage: app [--quiet] [--inbox K] [--impl=main|stl] [file]\n";
    }

    // Reads and runs every line of input
    template <class Impl>
    int run(std::istream& input, bool quiet, std::size_t inbox_k) {
        // TODO Replace with AlertService
        (void)quiet; (void)inbox_k; // Temporary warning silencers

        std::string line;
        while (std::getline(input, line)) {
            team6::Command cmd = team6::parse(line);

            switch (cmd.type) {
                case team6::Cmd::Skip:
                    break; // Do nothing
                case team6::Cmd::Unknown:
                    std::cout << "ERROR unknown command" << '\n';
                    break;
                case team6::Cmd::Bad:
                    std::cout << "ERROR bad command" << '\n';
                    break;
                case team6::Cmd::Sub:
                case team6::Cmd::Unsub:
                case team6::Cmd::Pub:
                case team6::Cmd::Price:
                case team6::Cmd::Tick:
                case team6::Cmd::Inbox:
                case team6::Cmd::History:
                case team6::Cmd::Stats:
                    std::cout << "TODO\n";
                    break;
            }
        }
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
            if (!team6::parse_uint(argv[i + 1], parsed_limit) || parsed_limit == 0) {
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
