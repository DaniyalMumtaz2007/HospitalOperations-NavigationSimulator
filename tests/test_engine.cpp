#include "Directory.hpp"
#include <iostream>
#include <cassert>
#include <algorithm>

int main() {
    Directory dir;

    // 1. Insertion & Duplicate Key Handling
    dir.insert("Cardiology", 101);
    dir.insert("Cardiology", 102);
    dir.insert("Cardiac Ward", 103);
    dir.insert("Casualty", 104);
    dir.insert("Radiology", 201);

    // 2. Exact Match
    auto cardio = dir.searchExact("Cardiology");
    assert(cardio.size() == 2);
    assert((cardio[0] == 101 && cardio[1] == 102) || (cardio[0] == 102 && cardio[1] == 101));

    // 3. Prefix Match
    auto cardPrefix = dir.searchPrefix("Card");
    assert(cardPrefix.size() == 3); // 101, 102, 103

    auto casPrefix = dir.searchPrefix("Cas");
    assert(casPrefix.size() == 1 && casPrefix[0] == 104);

    // 4. Missing Keys
    assert(dir.searchExact("Neurology").empty());
    assert(dir.searchPrefix("Z").empty());

    // 5. Removal
    bool removedOne = dir.remove("Cardiology", 101);
    assert(removedOne);
    assert(dir.searchExact("Cardiology").size() == 1);
    assert(dir.searchExact("Cardiology")[0] == 102);

    // Cardiac Ward must remain untouched
    assert(dir.searchExact("Cardiac Ward").size() == 1);

    // Remove remaining duplicate
    dir.remove("Cardiology", 102);
    assert(dir.searchExact("Cardiology").empty());
    assert(dir.searchPrefix("Card").size() == 1); // Only 103 remains

    std::cout << "All Directory unit tests passed successfully!\n";
    return 0;
}