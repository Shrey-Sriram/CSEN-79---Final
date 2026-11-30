// Unit tests for the helper functions in include/team6/Parser.h
#include "doctest/doctest.h"
#include "team6/Parser.h"

#include <string>
#include <vector>

using team6::format_price;
using team6::format_time;
using team6::parse_price;
using team6::parse;
using team6::split_words;
using team6::valid_topic;
using team6::parse_uint;
using team6::Cmd;
using team6::Command;
using team6::Delivery;

// A small helper: parse a price and return the cents, or -1 if it was invalid.
static long long cents_of(const std::string& s) {
    long long out = 12345;  // sentinel so we can see whether parse_price touched it
    return parse_price(s, out) ? out : -1;
}

TEST_CASE("format_time: minute of the simulated clock to D<day> HH:MM") {
    CHECK(format_time(0) == "D0 00:00");        // the start
    CHECK(format_time(480) == "D0 08:00");      // hours are zero padded
    CHECK(format_time(9) == "D0 00:09");        // minutes are zero padded
    CHECK(format_time(1439) == "D0 23:59");     // last minute of day 0
    CHECK(format_time(1440) == "D1 00:00");     // day rolls over
    CHECK(format_time(1500) == "D1 01:00");
    CHECK(format_time(4350) == "D3 00:30");
    CHECK(format_time(1440 * 10 + 61) == "D10 01:01");  // the day number is not padded
}

TEST_CASE("format_price: cents to dollars with exactly two decimals") {
    CHECK(format_price(0) == "0.00");
    CHECK(format_price(5) == "0.05");           // cents are zero padded
    CHECK(format_price(50) == "0.50");
    CHECK(format_price(100) == "1.00");
    CHECK(format_price(5010) == "50.10");
    CHECK(format_price(57900) == "579.00");
    CHECK(format_price(1234567) == "12345.67");
}

TEST_CASE("parse_price: valid prices become whole cents") {
    CHECK(cents_of("0") == 0);
    CHECK(cents_of("50") == 5000);
    CHECK(cents_of("600") == 60000);
    CHECK(cents_of("50.1") == 5010);            // one decimal digit means tens of cents
    CHECK(cents_of("50.10") == 5010);
    CHECK(cents_of("0.05") == 5);
    CHECK(cents_of("0.5") == 50);
    CHECK(cents_of("0.00") == 0);
    CHECK(cents_of("007") == 700);              // leading zeros are harmless
    CHECK(cents_of("579.00") == 57900);
}

TEST_CASE("parse_price: invalid input is rejected") {
    CHECK(cents_of("") == -1);
    CHECK(cents_of("abc") == -1);
    CHECK(cents_of("1.234") == -1);             // three decimals
    CHECK(cents_of("1.") == -1);                // dot with nothing after it
    CHECK(cents_of(".5") == -1);                // nothing before the dot
    CHECK(cents_of(".") == -1);
    CHECK(cents_of("-5") == -1);
    CHECK(cents_of("1.2.3") == -1);             // two dots
    CHECK(cents_of("5 0") == -1);               // embedded space
    CHECK(cents_of(" 5") == -1);
    CHECK(cents_of("5a") == -1);
    CHECK(cents_of("$5") == -1);
}

TEST_CASE("parse_price: a failed parse leaves the output untouched") {
    long long out = 777;
    CHECK_FALSE(parse_price("1.234", out));
    CHECK(out == 777);
    CHECK_FALSE(parse_price("", out));
    CHECK(out == 777);
}

TEST_CASE("parse_price and format_price round trip") {
    for (long long c : {0LL, 1LL, 99LL, 100LL, 5010LL, 57900LL, 123456LL}) {
        CHECK(cents_of(format_price(c)) == c);
    }
}

// ---------------------------------------------------------------------------
// split_words, parse_uint, valid_topic
// ---------------------------------------------------------------------------

TEST_CASE("split_words: splits on spaces and ignores extra spaces") {
    CHECK(split_words("").empty());
    CHECK(split_words("   ").empty());
    CHECK(split_words("a") == std::vector<std::string>{"a"});
    CHECK(split_words("a b  c") == std::vector<std::string>{"a", "b", "c"});
    CHECK(split_words("  a b  ") == std::vector<std::string>{"a", "b"});
}

TEST_CASE("parse_uint: whole numbers only") {
    long long out = 777;
    CHECK(parse_uint("0", out));   CHECK(out == 0);
    CHECK(parse_uint("480", out)); CHECK(out == 480);
    CHECK(parse_uint("999999999", out)); CHECK(out == 999999999);
    out = 777;
    CHECK_FALSE(parse_uint("", out));
    CHECK_FALSE(parse_uint("-3", out));
    CHECK_FALSE(parse_uint("12a", out));
    CHECK_FALSE(parse_uint("1.5", out));
    CHECK_FALSE(parse_uint("1000000000", out));        // 10 digits: refused (overflow guard)
    CHECK_FALSE(parse_uint("99999999999999999999", out));
    CHECK(out == 777);                                  // untouched on failure
}

TEST_CASE("valid_topic: no empty path pieces") {
    CHECK(valid_topic("news"));
    CHECK(valid_topic("news/sports/soccer"));
    CHECK(valid_topic("items/phones/pixel-10"));
    CHECK_FALSE(valid_topic(""));
    CHECK_FALSE(valid_topic("/news"));
    CHECK_FALSE(valid_topic("news/"));
    CHECK_FALSE(valid_topic("news//sports"));
    CHECK_FALSE(valid_topic("/"));
    CHECK_FALSE(valid_topic("news sports"));
    CHECK_FALSE(valid_topic("news\t/sports"));
    CHECK_FALSE(valid_topic("news/sports\r"));
}

// ---------------------------------------------------------------------------
// parse: one test case per command
// ---------------------------------------------------------------------------

TEST_CASE("parse: blank lines and comments are skipped") {
    CHECK(parse("").type == Cmd::Skip);
    CHECK(parse("   ").type == Cmd::Skip);
    CHECK(parse("# a comment").type == Cmd::Skip);
    CHECK(parse("#").type == Cmd::Skip);
    CHECK(parse("\r").type == Cmd::Skip);
}

TEST_CASE("parse: unknown words versus bad arguments") {
    CHECK(parse("HELLO").type == Cmd::Unknown);
    CHECK(parse("sub alice news").type == Cmd::Unknown);   // case sensitive
    CHECK(parse("SUB").type == Cmd::Bad);                  // known, bad arguments
    CHECK(parse("TICK").type == Cmd::Bad);
}

TEST_CASE("parse: STATS and TICK") {
    CHECK(parse("STATS").type == Cmd::Stats);
    CHECK(parse("STATS\r").type == Cmd::Stats);
    CHECK(parse("STATS now").type == Cmd::Bad);

    Command t = parse("TICK 480");
    CHECK(t.type == Cmd::Tick);
    CHECK(t.tick == 480);
    CHECK(parse("TICK 0").type == Cmd::Tick);
    CHECK(parse("TICK 480\r").tick == 480);
    CHECK(parse("TICK -5").type == Cmd::Bad);
    CHECK(parse("TICK abc").type == Cmd::Bad);
    CHECK(parse("TICK 1 2").type == Cmd::Bad);
    CHECK(parse("TICK 1000000000").type == Cmd::Bad);
}

TEST_CASE("parse: PRICE") {
    Command p = parse("PRICE items/phones/pixel-10 579.5");
    CHECK(p.type == Cmd::Price);
    CHECK(p.topic == "items/phones/pixel-10");
    CHECK(p.price == 57950);
    CHECK(parse("PRICE items/x 579\r").type == Cmd::Price);
    CHECK(parse("PRICE items/x").type == Cmd::Bad);
    CHECK(parse("PRICE items/x abc").type == Cmd::Bad);
    CHECK(parse("PRICE items/x 1.234").type == Cmd::Bad);
    CHECK(parse("PRICE items/x 579 extra").type == Cmd::Bad);
    CHECK(parse("PRICE items//x 579").type == Cmd::Bad);
    CHECK(parse("PRICE /x 579").type == Cmd::Bad);
}

TEST_CASE("parse: UNSUB") {
    Command u = parse("UNSUB alice news/sports");
    CHECK(u.type == Cmd::Unsub);
    CHECK(u.user == "alice");
    CHECK(u.topic == "news/sports");
    CHECK(parse("UNSUB alice").type == Cmd::Bad);
    CHECK(parse("UNSUB alice news extra").type == Cmd::Bad);
    CHECK(parse("UNSUB alice news//x").type == Cmd::Bad);
    CHECK(parse("UNSUB alice /news").type == Cmd::Bad);
}

TEST_CASE("parse: INBOX and HISTORY share one format") {
    Command a = parse("INBOX alice");
    CHECK(a.type == Cmd::Inbox);
    CHECK(a.user == "alice");
    CHECK(a.n == -1);                                    // count not given

    Command b = parse("INBOX alice 5");
    CHECK(b.type == Cmd::Inbox);
    CHECK(b.n == 5);

    CHECK(parse("HISTORY alice").type == Cmd::History);
    CHECK(parse("HISTORY alice 3").n == 3);

    for (const char* name : {"INBOX", "HISTORY"}) {
        std::string n = name;
        CHECK(parse(n).type == Cmd::Bad);                // no user
        CHECK(parse(n + " alice 0").type == Cmd::Bad);   // count must be positive
        CHECK(parse(n + " alice -3").type == Cmd::Bad);
        CHECK(parse(n + " alice abc").type == Cmd::Bad);
        CHECK(parse(n + " alice 5 6").type == Cmd::Bad);
    }
}

TEST_CASE("parse: PUB keeps the message exactly") {
    Command p = parse("PUB news/sports Goal scored");
    CHECK(p.type == Cmd::Pub);
    CHECK(p.topic == "news/sports");
    CHECK(p.message == "Goal scored");

    CHECK(parse("PUB P hi").message == "hi");                         // topic shaped like the command
    CHECK(parse("PUB news/sports  hello   world").message == "hello   world");  // inner spaces kept
    CHECK(parse("PUB news/x hi there  ").message == "hi there  ");    // trailing spaces kept
    CHECK(parse("PUB news/x # not a comment").message == "# not a comment");
    CHECK(parse("PUB news/x hi\r").message == "hi");
    CHECK(parse("  PUB news/x hi").message == "hi");                  // leading spaces

    CHECK(parse("PUB").type == Cmd::Bad);
    CHECK(parse("PUB news").type == Cmd::Bad);                        // no message
    CHECK(parse("PUB news/x   ").type == Cmd::Bad);
    CHECK(parse("PUB test//testing hi").type == Cmd::Bad);
}

TEST_CASE("parse: SUB without options delivers now") {
    Command s = parse("SUB alice news/sports");
    CHECK(s.type == Cmd::Sub);
    CHECK(s.user == "alice");
    CHECK(s.topic == "news/sports");
    CHECK(s.delivery == Delivery::Now);
    CHECK(s.options_text == "");
    CHECK(parse("SUB alice").type == Cmd::Bad);
    CHECK(parse("SUB alice news//x").type == Cmd::Bad);
    CHECK(parse("SUB alice news\t/sports").type == Cmd::Bad);
}

TEST_CASE("parse: SUB below") {
    Command s = parse("SUB alice items/x below 579.5");
    CHECK(s.type == Cmd::Sub);
    CHECK(s.delivery == Delivery::Below);
    CHECK(s.price == 57950);
    CHECK(s.options_text == "below 579.5");              // kept as typed
    CHECK(parse("SUB alice items/x below abc").type == Cmd::Bad);
    CHECK(parse("SUB alice items/x below 1.234").type == Cmd::Bad);
    CHECK(parse("SUB alice items/x below").type == Cmd::Bad);
}

TEST_CASE("parse: SUB at HH:MM") {
    Command s = parse("SUB alice news at 08:00");
    CHECK(s.type == Cmd::Sub);
    CHECK(s.delivery == Delivery::At);
    CHECK(s.time_of_day == 480);
    CHECK(s.options_text == "at 08:00");
    CHECK(parse("SUB alice news at 00:00").time_of_day == 0);
    CHECK(parse("SUB alice news at 23:59").time_of_day == 1439);
    for (const char* bad : {"24:00", "08:60", "8:00", "0800", "08-00", "ab:cd",
                            "0a:00", "08:0:", "/0:00", "08:000"}) {
        CHECK(parse(std::string("SUB alice news at ") + bad).type == Cmd::Bad);
    }
}

TEST_CASE("parse: SUB every H") {
    Command s = parse("SUB alice news every 6");
    CHECK(s.type == Cmd::Sub);
    CHECK(s.delivery == Delivery::Every);
    CHECK(s.period_hours == 6);
    CHECK(s.options_text == "every 6");
    CHECK(parse("SUB alice news every 0").type == Cmd::Bad);   // must be positive
    CHECK(parse("SUB alice news every abc").type == Cmd::Bad);
    CHECK(parse("SUB alice news every -2").type == Cmd::Bad);
    CHECK(parse("SUB alice news every 1.5").type == Cmd::Bad);
}

TEST_CASE("parse: SUB with an unknown option or wrong word count is bad") {
    CHECK(parse("SUB alice news sometimes 5").type == Cmd::Bad);
    CHECK(parse("SUB alice news at 08:00 extra").type == Cmd::Bad);
    CHECK(parse("SUB alice news at").type == Cmd::Bad);
    CHECK(parse("SUB alice news below 5 at 08:00").type == Cmd::Bad);   // two options
}
