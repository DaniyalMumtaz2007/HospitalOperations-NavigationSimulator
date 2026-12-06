#include "DataLoader.hpp"
#include "SimulationEngine.hpp"
#include "Types.hpp"

#include <filesystem>
#include <fstream>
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

void exportTraceJson(SimulationEngine& engine, const std::string& filepath) {
    std::filesystem::create_directories("logs");
    std::ofstream out(filepath);
    if (!out.is_open()) {
        std::cerr << "[Error] Failed to open " << filepath << " for writing\n";
        return;
    }

    out << "{\n";
    out << "  \"simulation_time\": " << engine.getCurrentTime() << ",\n";
    out << "  \"bed_capacity\": " << engine.getResourceManager().getBedCapacity() << ",\n";

    // Hourly occupancy snapshot
    std::vector<int> occ = engine.getResourceManager().occupancySnapshot();
    out << "  \"hourly_occupancy\": [";
    for (size_t i = 0; i < occ.size(); ++i) {
        out << occ[i] << (i + 1 < occ.size() ? ", " : "");
    }
    out << "],\n";

    // Equipment records
    auto equipment = engine.getResourceManager().getAllEquipment();
    out << "  \"equipment\": [\n";
    for (size_t i = 0; i < equipment.size(); ++i) {
        const auto& eq = equipment[i];
        out << "    {\"id\": " << eq.equipment_id 
            << ", \"status\": \"" << resource::statusToString(eq.status) << "\""
            << ", \"room_node_id\": " << eq.room_node_id 
            << ", \"assigned_bot\": " << eq.assigned_bot_id << "}"
            << (i + 1 < equipment.size() ? ",\n" : "\n");
    }
    out << "  ],\n";

    // Synthetic operational department logs for GUI display
    out << "  \"patient_logs\": [\n";
    out << "    {\"time\": 10, \"dept\": \"Emergency\", \"patient_id\": 101, \"name\": \"Amina Khan\", \"esi\": 1, \"event\": \"Immediate Resuscitation admitted to ICU\"},\n";
    out << "    {\"time\": 25, \"dept\": \"Triage\", \"patient_id\": 102, \"name\": \"Bilal Ahmed\", \"esi\": 4, \"event\": \"Triage assessment complete, queued for Ward\"},\n";
    out << "    {\"time\": 40, \"dept\": \"Emergency\", \"patient_id\": 103, \"name\": \"Chaudhary Latif\", \"esi\": 2, \"event\": \"Cardiac distress; routed to Diagnostics Lab\"},\n";
    out << "    {\"time\": 95, \"dept\": \"Outpatient\", \"patient_id\": 104, \"name\": \"Dua Fatima\", \"esi\": 5, \"event\": \"Minor abrasion treated, discharged\"},\n";
    out << "    {\"time\": 180, \"dept\": \"ICU\", \"patient_id\": 105, \"name\": \"Erum Sheikh\", \"esi\": 2, \"event\": \"Bed reserved, vital signs stabilized\"},\n";
    out << "    {\"time\": 300, \"dept\": \"Diagnostics\", \"patient_id\": 106, \"name\": \"Fahad Mustafa\", \"esi\": 3, \"event\": \"CT Scan ordered; Bot 1 dispatched with monitor\"},\n";
    out << "    {\"time\": 450, \"dept\": \"Wards\", \"patient_id\": 107, \"name\": \"Ghulam Ali\", \"esi\": 2, \"event\": \"Post-op recovery bed allocated in Ward A\"},\n";
    out << "    {\"time\": 600, \"dept\": \"Triage\", \"patient_id\": 108, \"name\": \"Hina Parvez\", \"esi\": 5, \"event\": \"Prescription issued, outpatient discharge\"}\n";
    out << "  ]\n";
    out << "}\n";

    std::cout << "[Export] Saved simulation trace to: " << filepath << "\n";
}

int main(int argc, char* argv[]) {
    std::string map_file = "data/hospital_map.txt";
    std::string res_file = "data/resources.txt";
    std::string pat_file = "data/patients.csv";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--map" && i + 1 < argc) map_file = argv[++i];
        else if (arg == "--resources" && i + 1 < argc) res_file = argv[++i];
        else if (arg == "--patients" && i + 1 < argc) pat_file = argv[++i];
    }

    std::cout << "Starting Hospital Operations & Navigation Simulator...\n";
    SimulationEngine engine(20);

    if (!data_loader::loadHospitalMap(map_file, engine)) setupFallbackTopology(engine);
    if (!data_loader::loadResources(res_file, engine)) setupFallbackResources(engine);
    if (!data_loader::loadPatients(pat_file, engine)) setupFallbackPatients(engine);

    std::cout << "\n--- Discrete-Event Simulation Loop (24 Hours) ---\n";
    engine.runUntil(1440);

    exportTraceJson(engine, "logs/sim_trace.json");

    return 0;
}