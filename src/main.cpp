#include "DataLoader.hpp"
#include "SimulationEngine.hpp"
#include "Types.hpp"

#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

void setupFallbackTopology(SimulationEngine& engine) {
    std::cout << "[Setup] Applying fallback hospital topology...\n";
    engine.registerLocation("Entrance", 0, 0.0, 0.0);
    engine.registerLocation("Triage", 1, 15.0, 0.0);
    engine.registerLocation("Waiting_Room", 2, 15.0, 12.0);
    engine.registerLocation("Diagnostics_Lab", 3, 35.0, 12.0);
    engine.registerLocation("Pharmacy", 4, 35.0, 0.0);
    engine.registerLocation("Storage_Depot", 5, 55.0, 0.0);
    engine.registerLocation("ICU", 6, 55.0, 20.0);
    engine.registerLocation("Ward_A", 7, 75.0, 0.0);
    engine.registerLocation("Ward_B", 8, 75.0, 20.0);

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
}

void setupFallbackResources(SimulationEngine& engine) {
    std::cout << "[Setup] Applying fallback equipment registry...\n";
    engine.getResourceManager().registerEquipment(501, 5);
    engine.getResourceManager().registerEquipment(502, 5);
    engine.getResourceManager().registerEquipment(503, 3);

    engine.scheduleEvent(Event{30, 2001, EventType::EQUIPMENT_DISPATCH, 501});
    engine.scheduleEvent(Event{200, 2002, EventType::EQUIPMENT_DISPATCH, 502});
}

void setupFallbackPatients(SimulationEngine& engine) {
    std::cout << "[Setup] Applying fallback patient cohort...\n";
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
}

void printDashboard(SimulationEngine& engine) {
    std::cout << "\n=======================================================\n";
    std::cout << "     HONS: 24-HOUR HOSPITAL SIMULATION DASHBOARD       \n";
    std::cout << "=======================================================\n";
    std::cout << "Simulation Final Clock: " << engine.getCurrentTime() << " min ("
              << (engine.getCurrentTime() / 60) << "h " 
              << (engine.getCurrentTime() % 60) << "m)\n\n";

    std::cout << "--- Resource Occupancy (24-Hour Timeline) ---\n";
    std::vector<int> occ = engine.getResourceManager().occupancySnapshot();
    std::cout << "Hourly Bed Peak: \n";
    for (int block = 0; block < 4; ++block) {
        int start_h = block * 6;
        int end_h = start_h + 5;
        std::cout << "  H" << std::setw(2) << start_h << "-H" << std::setw(2) << end_h << " : ";
        for (int h = start_h; h <= end_h && h < 24; ++h) {
            std::cout << std::setw(2) << occ[h] << " ";
        }
        std::cout << "\n";
    }

    int peak = engine.getResourceManager().queryMaxOccupancy(0, 23);
    int cap = engine.getResourceManager().getBedCapacity();
    std::cout << "Peak Daily Occupancy : " << peak << " / " << cap << " beds\n";
    std::cout << "Capacity Alert Tripped: " 
              << (engine.getResourceManager().hasAlert() ? "YES" : "NO") << "\n\n";

    std::cout << "--- Equipment Asset Status ---\n";
    auto eq_list = engine.getResourceManager().getAllEquipment();
    for (const auto& eq : eq_list) {
        std::cout << "  Equipment #" << eq.equipment_id 
                  << " | Room: Node " << std::setw(2) << eq.room_node_id 
                  << " | Status: " << resource::statusToString(eq.status)
                  << " | Assigned Bot: " 
                  << (eq.assigned_bot_id == resource::NO_BOT ? "None" : std::to_string(eq.assigned_bot_id))
                  << "\n";
    }

    std::cout << "\n--- Directory Subsystem Verification ---\n";
    auto icu_matches = engine.getDirectory().searchPrefix("ICU");
    auto ward_matches = engine.getDirectory().searchPrefix("Ward");
    std::cout << "  Trie Prefix Search ['ICU']: " << icu_matches.size() << " match(es) located\n";
    std::cout << "  Trie Prefix Search ['Ward']: " << ward_matches.size() << " match(es) located\n";

    std::cout << "\n=======================================================\n";
    std::cout << "            SIMULATION EXECUTION COMPLETED             \n";
    std::cout << "=======================================================\n";
}

int main(int argc, char* argv[]) {
    std::string map_file = "data/hospital_map.txt";
    std::string res_file = "data/resources.txt";
    std::string pat_file = "data/patients.csv";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--map" && i + 1 < argc) {
            map_file = argv[++i];
        } else if (arg == "--resources" && i + 1 < argc) {
            res_file = argv[++i];
        } else if (arg == "--patients" && i + 1 < argc) {
            pat_file = argv[++i];
        }
    }

    std::cout << "Starting Hospital Operations & Navigation Simulator...\n";
    SimulationEngine engine(20);

    // Load topology
    if (!data_loader::loadHospitalMap(map_file, engine)) {
        setupFallbackTopology(engine);
    }

    // Load resources
    if (!data_loader::loadResources(res_file, engine)) {
        setupFallbackResources(engine);
    }

    // Load patient cohort
    if (!data_loader::loadPatients(pat_file, engine)) {
        setupFallbackPatients(engine);
    }

    std::cout << "\n--- Discrete-Event Simulation Loop (24 Hours) ---\n";
    engine.runSimulation(1440);

    printDashboard(engine);

    return 0;
}