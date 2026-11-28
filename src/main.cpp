#include <iostream>
#include <string>
#include "team6/Parser.h"

using namespace std;

int main() {

    string line;

    while (getline(cin, line)) {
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