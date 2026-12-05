#include "DataLoader.hpp"
#include "SimulationEngine.hpp"
#include "Types.hpp"

#include <iomanip>
#include <iostream>

void setupFallbackScenario(SimulationEngine& engine) {
    std::cout << "[Setup] Applying default fallback hospital topology and resources...\n";

    // 1. Hospital layout
    engine.registerLocation("Entrance", 0, 0.0, 0.0);
    engine.registerLocation("Triage", 1, 15.0, 0.0);
    engine.registerLocation("Waiting_Room", 2, 15.0, 12.0);
    engine.registerLocation("Diagnostics_Lab", 3, 35.0, 12.0);
    engine.registerLocation("Pharmacy", 4, 35.0, 0.0);
    engine.registerLocation("Storage_Depot", 5, 55.0, 0.0);
    engine.registerLocation("ICU", 6, 55.0, 20.0);
    engine.registerLocation("Ward_A", 7, 75.0, 0.0);
    engine.registerLocation("Ward_B", 8, 75.0, 20.0);

    // 2. Corridors
    engine.addCorridor(0, 1);
    engine.addCorridor(1, 2);
    engine.addCorridor(1, 4);
    engine.addCorridor(2, 3);
    engine.addCorridor(3, 4);
    engine.addCorridor(4, 5);
    engine.addCorridor(3, 6);
    engine.addCorridor(5, 6);
    engine.addCorridor(5, 7);
    engine.addCorridor(6, 8);
    engine.addCorridor(7, 8);

    // 3. Equipment registry (Equipment ID, Room Node ID)
    engine.getResourceManager().registerEquipment(501, 5); // Crash Cart in Storage
    engine.getResourceManager().registerEquipment(502, 5); // Portable X-Ray in Storage
    engine.getResourceManager().registerEquipment(503, 3); // Mobile Ultrasound in Lab

    // 4. Default Patient stream across shifts
    std::vector<Patient> fallback_patients = {
        {101, "Amina Khan", 10, 92, TriageLevel::RESUSCITATION, resource::NO_BED},
        {102, "Bilal Ahmed", 25, 45, TriageLevel::SEMI_URGENT, resource::NO_BED},
        {103, "Chaudhary Latif", 40, 80, TriageLevel::EMERGENT, resource::NO_BED},
        {104, "Dua Fatima", 95, 30, TriageLevel::NON_URGENT, resource::NO_BED},
        {105, "Erum Sheikh", 180, 88, TriageLevel::EMERGENT, resource::NO_BED},
        {106, "Fahad Mustafa", 300, 60, TriageLevel::URGENT, resource::NO_BED},
        {107, "Ghulam Ali", 450, 75, TriageLevel::EMERGENT, resource::NO_BED},
        {108, "Hina Parvez", 600, 20, TriageLevel::NON_URGENT, resource::NO_BED}
    };

    for (const auto& p : fallback_patients) {
        engine.registerPatient(p);
        engine.scheduleEvent(Event{p.arrival_time, 1000 + p.id, EventType::PATIENT_ARRIVAL, p.id});
    }

    // Schedule sample equipment deliveries
    engine.scheduleEvent(Event{30, 2001, EventType::EQUIPMENT_DISPATCH, 501});
    engine.scheduleEvent(Event{200, 2002, EventType::EQUIPMENT_DISPATCH, 502});
}

void printDashboard(SimulationEngine& engine) {
    std::cout << "\n=======================================================\n";
    std::cout << "     HONS: 24-HOUR HOSPITAL SIMULATION DASHBOARD       \n";
    std::cout << "=======================================================\n";

    std::cout << "Simulation Final Clock: " << engine.getCurrentTime() << " min ("
              << (engine.getCurrentTime() / 60) << "h "
              << (engine.getCurrentTime() % 60) << "m)\n";

    std::cout << "\n--- Resource Occupancy (24-Hour Timeline) ---\n";
    auto snapshot = engine.getResourceManager().occupancySnapshot();
    std::cout << "Hourly Bed Peak: ";
    for (size_t hour = 0; hour < snapshot.size(); ++hour) {
        if (hour % 6 == 0) std::cout << "\n  H" << std::setw(2) << hour << "-H" << std::setw(2) << (hour + 5) << " : ";
        std::cout << std::setw(2) << snapshot[hour] << " ";
    }
    std::cout << "\n";

    int peakOccupancy = engine.getResourceManager().queryMaxOccupancy(0, 23);
    std::cout << "Peak Daily Occupancy : " << peakOccupancy << " / "
              << engine.getResourceManager().getBedCapacity() << " beds\n";
    std::cout << "Capacity Alert Tripped: " << (engine.getResourceManager().hasAlert() ? "YES" : "NO") << "\n";

    std::cout << "\n--- Equipment Asset Status ---\n";
    auto eqList = engine.getResourceManager().getAllEquipment();
    for (const auto& eq : eqList) {
        std::cout << "  Equipment #" << eq.equipment_id 
                  << " | Room: Node " << std::setw(2) << eq.room_node_id
                  << " | Status: " << resource::statusToString(eq.status)
                  << " | Assigned Bot: " << (eq.assigned_bot_id == resource::NO_BOT ? "None" : std::to_string(eq.assigned_bot_id))
                  << "\n";
    }

    std::cout << "\n--- Directory Subsystem Verification ---\n";
    auto icuMatches = engine.getDirectory().searchPrefix("ICU");
    std::cout << "  Trie Prefix Search ['ICU']: " << icuMatches.size() << " match(es) located\n";
    auto wardMatches = engine.getDirectory().searchPrefix("Ward");
    std::cout << "  Trie Prefix Search ['Ward']: " << wardMatches.size() << " match(es) located\n";

    std::cout << "\n=======================================================\n";
    std::cout << "            SIMULATION EXECUTION COMPLETED             \n";
    std::cout << "=======================================================\n";
}

int main() {
    std::cout << "Starting Hospital Operations & Navigation Simulator...\n";

    // Initialize with 20 beds capacity
    SimulationEngine engine(20);

    // Attempt to load external datasets from data/
    bool hasMap = data_loader::loadHospitalMap("data/hospital_map.txt", engine);
    bool hasRes = data_loader::loadResources("data/resources.txt", engine);
    bool hasPts = data_loader::loadPatients("data/patients.csv", engine);

    // Fall back to default scenario if data files are missing
    if (!hasMap || !hasRes || !hasPts) {
        setupFallbackScenario(engine);
    }

    std::cout << "\n--- Discrete-Event Simulation Loop (24 Hours) ---\n";
    // Run simulation clock through minute 1440 (full 24-hour cycle)
    engine.runUntil(1440);

    // Output summary metrics
    printDashboard(engine);

    return 0;
}