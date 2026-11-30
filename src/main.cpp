#include <fstream>
#include <iostream>
#include <cstddef>
#include <string>

#include "team6/Parser.h"
#include "team6/AlertService.h"

namespace team6 { // TODO Figure out what's going on with the structure of main to rearrange at the end

    // Prints how to run the app to standard error
    void print_usage() {
        std::cerr << "Usage: app [--quiet] [--inbox K] [--impl=main|stl] [file]\n";
    }

    // Reads and runs every line of input
    template <class Impl>
    int run(istream& input, bool quiet, size_t inbox_k) {
        // TODO Replace with AlertService
        (void)quiet; (void)inbox_k; // Temporary warning silencers
        
        string line;
        while (getline(input, line)) {
            team6::Command cmd = team6::parse(line);

            switch (cmd.type) {
                case team6::Cmd::Skip:
                    break; // Do nothing
                case team6::Cmd::Unknown:
                    cout << "ERROR unknown command" << '\n';
                    break;
                case team6::Cmd::Bad:
                    cout << "ERROR bad command" << '\n';
                    break;
                case team6::Cmd::Sub:
                case team6::Cmd::Unsub:
                case team6::Cmd::Pub:
                case team6::Cmd::Price:
                case team6::Cmd::Tick:
                case team6::Cmd::Inbox:
                case team6::Cmd::History:
                case team6::Cmd::Stats:
                    cout << "TODO\n";
                    break;
            }
        }
    }

} // namespace team6

int main(int argc, char* argv[]) {
    bool quiet = false;
    std::size_t inbox_limit = 10;
    std::string input_path;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];

        if (arg == "--quiet") {
            quiet = true;
        } else if (arg == "--inbox") {
            if (i + 1 >= argc) {
                print_usage();
                return 1;
            }

            long long parsed_limit = 0;
            if (!team6::parse_uint(argv[i + 1], parsed_limit) || parsed_limit == 0) {
                print_usage();
                return 1;
            }
            inbox_limit = static_cast<std::size_t>(parsed_limit);
            ++i;
        } else if (arg.rfind("--impl=", 0) == 0) {
            const std::string implementation = arg.substr(7);
            if (implementation != "main" && implementation != "stl") {
                print_usage();
                return 1;
            }
            // AlertService currently selects its data structures at compile time.
            // Keep accepting the documented flag until runtime implementation
            // selection is connected to the service.
        } else if (!arg.empty() && arg[0] == '-') {
            print_usage();
            return 1;
        } else if (input_path.empty()) {
            input_path = arg;
        } else {
            print_usage();
            return 1;
        }
    }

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

    // team6::AlertService service(inbox_limit, quiet);
    // service.run(*input);
    return 0;
}
