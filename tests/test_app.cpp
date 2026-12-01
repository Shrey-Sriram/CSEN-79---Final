// Whole-app tests: run command scripts through AlertService and compare the output
#include "doctest/doctest.h"
#include "team6/AlertService.h"
#include "team6/Impls.h"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

    // Reads a whole file; tries the path from the repo root, then from build/
    std::string read_file(const std::string& path) {
        for (const std::string& prefix : {std::string(""), std::string("../")}) {
            std::ifstream in(prefix + path);
            if (in) {
                std::ostringstream text;
                text << in.rdbuf();
                return text.str();
            }
        }
        FAIL("cannot open " << path << " (run ./build/tests from the repo root)");
        return "";
    }

    // Runs every line of input through AlertService<Impl>; drops STATS lines like the sample check
    template <class Impl>
    std::string run_app(const std::string& input, std::size_t inbox_k = 10) {
        std::ostringstream out;
        team6::AlertService<Impl> service(out, false, inbox_k);

        std::istringstream lines(input);
        std::string line;
        while (std::getline(lines, line))
            service.execute(line);

        std::istringstream printed(out.str());
        std::string kept;
        while (std::getline(printed, line))
            if (line.rfind("STATS", 0) != 0)
                kept += line + '\n';
        return kept;
    }

    const std::vector<std::string> scripts = {
        "01_sub_errors", "02_pub_deepest", "03_price_rearm", "04_price_order",
        "05_at_daily", "06_every_fires", "07_unsub_held", "08_inbox_history",
    };

} // namespace

TEST_CASE("sample p2_demo matches the expected output with both implementations") {
    std::string input = read_file("samples/p2_demo.txt");
    std::string expected = read_file("samples/p2_demo.expected.txt");

    CHECK(run_app<team6::MainImpl>(input) == expected);
    CHECK(run_app<team6::StlImpl>(input) == expected);
}

TEST_CASE("every script in tests/scripts matches its expected output with both implementations") {
    for (const std::string& name : scripts) {
        INFO("script: " << name);
        std::string input = read_file("tests/scripts/" + name + ".txt");
        std::string expected = read_file("tests/scripts/" + name + ".expected.txt");

        CHECK(run_app<team6::MainImpl>(input) == expected);
        CHECK(run_app<team6::StlImpl>(input) == expected);
    }
}

TEST_CASE("--impl=main and --impl=stl print the same thing") {
    std::string input = read_file("samples/p2_demo.txt");
    for (const std::string& name : scripts)
        input += read_file("tests/scripts/" + name + ".txt");

    CHECK(run_app<team6::MainImpl>(input) == run_app<team6::StlImpl>(input));
}

TEST_CASE("--inbox K keeps only the last K alerts") {
    std::string input = "SUB u t\nPUB t a\nPUB t b\nPUB t c\nINBOX u\n";
    std::string expected =
        "OK SUB u t\n"
        "ALERT D0 00:00 u t a\nALERT D0 00:00 u t b\nALERT D0 00:00 u t c\n"
        "ALERT D0 00:00 u t b\nALERT D0 00:00 u t c\nEND\n";

    CHECK(run_app<team6::MainImpl>(input, 2) == expected);
    CHECK(run_app<team6::StlImpl>(input, 2) == expected);
}

TEST_CASE("--quiet prints only STATS lines") {
    std::ostringstream out;
    team6::AlertService<team6::MainImpl> service(out, true, 10);
    for (const char* line : {"SUB u t", "PUB t hi", "INBOX u", "BAD", "STATS"})
        service.execute(line);

    std::istringstream printed(out.str());
    std::string line;
    int stats_lines = 0;
    while (std::getline(printed, line)) {
        CHECK(line.rfind("STATS ", 0) == 0);
        ++stats_lines;
    }
    CHECK(stats_lines > 0);
}
