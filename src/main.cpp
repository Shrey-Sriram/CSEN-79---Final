#include <cstddef>
#include <fstream>
#include <iostream>
#include <string>
#include "team6/Impls.h"
#include "team6/Parser.h"

using namespace std;

// Prints how to run the app to standard error
void print_usage() {
    cerr << "Usage: app [--quiet] [--inbox K] [--impl=main|stl] [file]" << '\n';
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

    return 0;
}

int main(int argc, char* argv[]) {
    bool quiet = false;
    size_t inbox_k = 10; // Default k from spec
    string impl = "main";
    string file_path; // Read standard input if empty

    for (int i = 1; i < argc; ++i) { // Flag checker
        string arg = argv[i];

        if (arg == "--quiet") { // Argument equals
            quiet = true;
        }
        else if (arg == "--inbox") {
            if (i + 1 >= argc) { // No next word
                print_usage();
                return 1; // Should be K argument after
            }

            std::string k_arg = argv[i + 1];
            long long k_value = 0;
            if (team6::parse_uint(k_arg, k_value) && k_value > 0) { // Valid K value
                inbox_k = static_cast<size_t>(k_value); // Safer cast
                ++i; // Skip indexing it
            }
            else {
                print_usage();
                return 1;
            }
        }
        else if (arg.rfind("--impl=", 0) == 0) { // Argument starts with
            impl = arg.substr(7); // Rest of that argument after =
            if (impl != "main" && impl != "stl") {
                print_usage();
                return 1;
            }
        }
        else if (arg.rfind("-", 0) == 0) { // Unknown flag
            print_usage();
            return 1;
        }
        else {
            if (!file_path.empty()) { // Multiple files not allowed
                print_usage();
                return 1;
            }
            else {
                file_path = arg;
            }
        }
    }

    // File path
    ifstream file;
    if (!file_path.empty()) { // File was given
        file.open(file_path);
        if (!file) {
            cerr << "Cannot open " << file_path << '\n';
            return 1;
        }
    }
    istream& input = (file_path.empty() ? cin : file);

    if (impl == "stl")
        return run<team6::StlImpl>(input, quiet, inbox_k);
    else
        return run<team6::MainImpl>(input, quiet, inbox_k);
}