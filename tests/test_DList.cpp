
#include <cassert>
#include <iostream>

#include "../include/team6/DList.h"

int main() {

    team6::DList<int> list;

    // Empty list
    assert(list.empty());
    assert(list.size() == 0);
    assert(list.check_invariants());

    // Insert elements
    auto* first = list.push_back(10);
    list.push_back(20);
    list.push_front(5);

    assert(list.size() == 3);
    assert(*list.front() == 5);
    assert(*list.back() == 20);
    assert(list.check_invariants());

    // Remove a middle element
    assert(list.erase(first));

    assert(list.size() == 2);
    assert(list.check_invariants());

    // Remove first element
    auto first_value = list.pop_front();

    assert(first_value.has_value());
    assert(*first_value == 5);
    assert(list.check_invariants());

    // Remove last element
    auto last_value = list.pop_back();

    assert(last_value.has_value());
    assert(*last_value == 20);
    assert(list.empty());
    assert(list.check_invariants());

    // Reuse after becoming empty
    list.push_back(100);
    assert(list.size() == 1);
    assert(list.check_invariants());

    // Copy constructor
    team6::DList<int> copied(list);

    assert(copied.size() == 1);
    assert(*copied.front() == 100);

    // Clear
    list.clear();
    assert(list.empty());
    assert(list.check_invariants());

    std::cout << "All DList tests passed!\n";

    return 0;
}
