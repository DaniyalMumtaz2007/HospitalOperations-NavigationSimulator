#include "Directory.hpp"
#include "EventQueue.hpp"
#include "SimulationEngine.hpp"
#include "Types.hpp"
#include <iostream>
#include <cassert>

void test_directory() {
    Directory dir;
    dir.insert("ICU_A", 101);
    dir.insert("ICU_B", 102);
    dir.insert("Triage", 201);

    auto exact = dir.searchExact("ICU_A");
    assert(exact.size() == 1 && exact[0] == 101);

    auto prefix = dir.searchPrefix("ICU");
    assert(prefix.size() == 2);

    assert(dir.remove("ICU_A", 101));
    assert(dir.searchExact("ICU_A").empty());
    std::cout << "Directory unit tests passed successfully!\n";
}

void test_event_queue() {
    EventQueue eq;
    eq.push(Event{50, 1, EventType::PATIENT_ARRIVAL, 10});
    eq.push(Event{20, 2, EventType::EQUIPMENT_DISPATCH, 5});
    eq.push(Event{50, 3, EventType::BED_ASSIGNED, 10});

    assert(eq.size() == 3);
    Event e1 = eq.pop();
    assert(e1.event_time == 20 && e1.event_id == 2);

    Event e2 = eq.pop();
    assert(e2.event_time == 50 && e2.event_id == 1);

    Event e3 = eq.pop();
    assert(e3.event_time == 50 && e3.event_id == 3);
    assert(eq.empty());
    std::cout << "EventQueue unit tests passed successfully!\n";
}

void test_simulation_engine() {
    SimulationEngine engine(10);

    engine.registerLocation("Entrance", 0, 0.0, 0.0);
    engine.registerLocation("Ward_A", 1, 30.0, 40.0); // distance = 50.0m
    engine.addCorridor(0, 1);

    Patient p1{1001, "Test Patient", 0, 85, TriageLevel::EMERGENT, resource::NO_BED};
    engine.registerPatient(p1);

    engine.getResourceManager().registerEquipment(501, 0);

    // Schedule arrival and equipment dispatch
    engine.scheduleEvent(Event{0, 100, EventType::PATIENT_ARRIVAL, 1001});
    engine.scheduleEvent(Event{10, 101, EventType::EQUIPMENT_DISPATCH, 501});

    // Step through the timeline
    assert(engine.step()); // Arrival at t=0
    assert(engine.getCurrentTime() == 0);
    assert(engine.getTriageEngine().hasReadyPatient());

    assert(engine.step()); // Bed assigned at t=5 (scheduled by arrival)
    assert(engine.getCurrentTime() == 5);

    assert(engine.step()); // Equipment dispatch at t=10
    assert(engine.getCurrentTime() == 10);
    const auto* eqRec = engine.getResourceManager().getEquipment(501);
    assert(eqRec != nullptr && eqRec->status == resource::EquipmentStatus::IN_TRANSIT);

    // Run remaining cascade (Bot arrival + Discharge)
    engine.runUntil(300);
    assert(engine.getCurrentTime() >= 185);
    assert(eqRec->status == resource::EquipmentStatus::IN_USE);

    std::cout << "SimulationEngine integration tests passed successfully!\n";
}

int main() {
    test_directory();
    test_event_queue();
    test_simulation_engine();
    std::cout << "All Member 4 engine and integration tests passed!\n";
    return 0;
}