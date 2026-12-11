#ifndef DATA_LOADER_HPP
#define DATA_LOADER_HPP

#include "SimulationEngine.hpp"
#include "Types.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace data_loader {

inline std::string trim(const std::string& str) {
    const auto first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const auto last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

inline std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> tokens;
    std::stringstream ss(line);
    std::string token;
    while (std::getline(ss, token, ',')) {
        tokens.push_back(trim(token));
    }
    return tokens;
}

// ---------------------------------------------------------------------------
// 1. Load Hospital Floor Plan: data/hospital_map.txt
// ---------------------------------------------------------------------------
inline bool loadHospitalMap(const std::string& filepath, SimulationEngine& engine) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "[DataLoader] Warning: Could not open " << filepath 
                  << ". Using default topological graph.\n";
        return false;
    }

    std::string line;
    enum Section { NONE, NODES, EDGES } current_section = NONE;

    while (std::getline(file, line)) {
        std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') {
            if (cleaned.find("# NODES") != std::string::npos) current_section = NODES;
            else if (cleaned.find("# EDGES") != std::string::npos) current_section = EDGES;
            continue;
        }

        auto tokens = splitCsv(cleaned);
        if (current_section == NODES && tokens.size() >= 4) {
            int id = std::stoi(tokens[0]);
            std::string name = tokens[1];
            double x = std::stod(tokens[2]);
            double y = std::stod(tokens[3]);
            engine.registerLocation(name, id, x, y);
        } else if (current_section == EDGES && tokens.size() >= 2) {
            int u = std::stoi(tokens[0]);
            int v = std::stoi(tokens[1]);
            engine.addCorridor(u, v);
        }
    }
    std::cout << "[DataLoader] Loaded hospital map from " << filepath << "\n";
    return true;
}

// ---------------------------------------------------------------------------
// 2. Load Patient Stream: data/patients.csv
// ---------------------------------------------------------------------------
inline bool loadPatients(const std::string& filepath, SimulationEngine& engine) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "[DataLoader] Warning: Could not open " << filepath 
                  << ". Fallback dataset will be used.\n";
        return false;
    }

    std::string line;
    bool header_skipped = false;
    int count = 0;

    while (std::getline(file, line)) {
        std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;

        if (!header_skipped) {
            header_skipped = true;
            if (cleaned.find("patient_id") != std::string::npos) continue;
        }

        auto tokens = splitCsv(cleaned);
        if (tokens.size() >= 5) {
            Patient p{};
            p.id = std::stoi(tokens[0]);
            p.name = tokens[1];
            p.arrival_time = std::stoi(tokens[2]);
            p.acuity_score = std::clamp(std::stoi(tokens[3]), 1, 100);
            p.level = static_cast<TriageLevel>(std::stoi(tokens[4]));
            p.assigned_bed_id = resource::NO_BED;

            engine.registerPatient(p);
            engine.scheduleEvent(Event{p.arrival_time, 1000 + p.id, EventType::PATIENT_ARRIVAL, p.id});
            ++count;
        }
    }
    std::cout << "[DataLoader] Ingested " << count << " patient arrival traces from " << filepath << "\n";
    return count > 0;
}

// ---------------------------------------------------------------------------
// 3. Load Resources: data/resources.txt
// ---------------------------------------------------------------------------
inline bool loadResources(const std::string& filepath, SimulationEngine& engine) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "[DataLoader] Warning: Could not open " << filepath 
                  << ". Using default equipment and bed pool.\n";
        return false;
    }

    std::string line;
    enum Section { NONE, EQUIPMENT } current_section = NONE;

    while (std::getline(file, line)) {
        std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') {
            if (cleaned.find("# EQUIPMENT") != std::string::npos) current_section = EQUIPMENT;
            continue;
        }

        if (cleaned.rfind("BED_CAPACITY:", 0) == 0) {
            continue;
        }

        auto tokens = splitCsv(cleaned);
        if (current_section == EQUIPMENT && tokens.size() >= 2) {
            int eq_id = std::stoi(tokens[0]);
            int room_id = std::stoi(tokens[1]);
            engine.getResourceManager().registerEquipment(eq_id, room_id);
        }
    }
    std::cout << "[DataLoader] Configured resources from " << filepath << "\n";
    return true;
}

} // namespace data_loader

#endif // DATA_LOADER_HPP