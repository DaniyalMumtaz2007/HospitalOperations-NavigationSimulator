#include "Directory.hpp"
#include "EventQueue.hpp"
#include "Types.hpp"
#include <iostream>
#include <cassert>
#include <algorithm>
#include <stdexcept>
int main() {
    // -------------------------------------------------------------------------
    // 1. Directory Tests
    // -------------------------------------------------------------------------
    Directory dir;

    dir.insert("Cardiology", 101);
    dir.insert("Cardiology", 102);
    dir.insert("Cardiac Ward", 103);
    dir.insert("Casualty", 104);
    dir.insert("Radiology", 201);

    auto cardio = dir.searchExact("Cardiology");
    assert(cardio.size() == 2);
    assert((cardio[0] == 101 && cardio[1] == 102) || (cardio[0] == 102 && cardio[1] == 101));

    auto cardPrefix = dir.searchPrefix("Card");
    assert(cardPrefix.size() == 3);

    auto casPrefix = dir.searchPrefix("Cas");
    assert(casPrefix.size() == 1 && casPrefix[0] == 104);

    assert(dir.searchExact("Neurology").empty());
    assert(dir.searchPrefix("Z").empty());

    bool removedOne = dir.remove("Cardiology", 101);
    assert(removedOne);
    assert(dir.searchExact("Cardiology").size() == 1);
    assert(dir.searchExact("Cardiology")[0] == 102);
    assert(dir.searchExact("Cardiac Ward").size() == 1);

    dir.remove("Cardiology", 102);
    assert(dir.searchExact("Cardiology").empty());
    assert(dir.searchPrefix("Card").size() == 1);

    std::cout << "All Directory unit tests passed successfully!\n";

    // -------------------------------------------------------------------------
    // 2. EventQueue Tests
    // -------------------------------------------------------------------------
    EventQueue eq;
    assert(eq.empty());
    assert(eq.size() == 0);

    // Push events out of chronological order
    eq.push(Event{105, 10, EventType::PATIENT_DISCHARGED, 101});
    eq.push(Event{45, 2, EventType::PATIENT_ARRIVAL, 102});
    eq.push(Event{12, 5, EventType::EQUIPMENT_DISPATCH, 501});
    eq.push(Event{45, 8, EventType::BED_ASSIGNED, 102}); // Identical timestamp (45), tie-breaker by event_id

    assert(eq.size() == 4);
    assert(!eq.empty());

    // 1st pop: smallest event_time (12)
    Event e1 = eq.pop();
    assert(e1.event_time == 12 && e1.event_id == 5);

    // 2nd pop: event_time 45, lower id (2)
    Event e2 = eq.pop();
    assert(e2.event_time == 45 && e2.event_id == 2);

    // 3rd pop: event_time 45, higher id (8)
    Event e3 = eq.pop();
    assert(e3.event_time == 45 && e3.event_id == 8);

    // 4th pop: latest event_time (105)
    Event e4 = eq.pop();
    assert(e4.event_time == 105 && e4.event_id == 10);

    assert(eq.empty());
    assert(eq.size() == 0);

    // Exception handling check on empty pop
    bool exceptionCaught = false;
    try {
        eq.pop();
    } catch (const std::runtime_error&) {
        exceptionCaught = true;
    }
    assert(exceptionCaught);

    std::cout << "All EventQueue unit tests passed successfully!\n";
    return 0;
}