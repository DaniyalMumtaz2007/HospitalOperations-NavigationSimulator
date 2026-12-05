#include "Directory.hpp"
#include "EventQueue.hpp"
#include "ResourceManager.hpp"
#include "Types.hpp"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>

void benchmarkDirectory() {
    Directory dir;
    std::vector<std::string> rooms = {
        "Emergency_ICU_North", "Emergency_ICU_South", "Emergency_Triage_A",
        "Emergency_Triage_B", "General_Ward_East_1", "General_Ward_East_2",
        "Radiology_CT_Scan", "Radiology_XRay_1", "Pediatric_Care_Unit"
    };

    for (size_t i = 0; i < rooms.size(); ++i) {
        dir.insert(rooms[i], static_cast<int>(i));
    }

    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < 10000; ++i) {
        auto results = dir.searchPrefix("Emergency");
    }
    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();

    std::cout << "[Benchmark] Directory (Trie 10k Prefix Searches): " << elapsed << " us\n";
}

void benchmarkEventQueue() {
    EventQueue queue;
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> dist(0, 1440);

    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < 10000; ++i) {
        queue.push(Event{dist(rng), i, EventType::PATIENT_ARRIVAL, i});
    }
    while (!queue.empty()) {
        queue.pop();
    }
    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();

    std::cout << "[Benchmark] EventQueue (10k Push + 10k Pop): " << elapsed << " us\n";
}

void benchmarkResourceManager() {
    resource::ResourceManager rm(50);
    // Seed initial occupancy across slots
    for (int h = 0; h < 24; ++h) {
        rm.bookBed(h, (h * 7) % 45);
    }

    // Benchmark 1: Segment Tree Range Maximum Queries
    auto start_st = std::chrono::high_resolution_clock::now();
    int dummy = 0;
    for (int i = 0; i < 50000; ++i) {
        dummy += rm.queryMaxOccupancy(0, 23);
    }
    auto end_st = std::chrono::high_resolution_clock::now();
    auto elapsed_st = std::chrono::duration_cast<std::chrono::microseconds>(end_st - start_st).count();

    std::cout << "[Benchmark] ResourceManager (50k Segment Tree Queries): " 
              << elapsed_st << " us (Checksum: " << dummy << ")\n";

    // Benchmark 2: Custom Hash Map Equipment Index Lookups
    for (int id = 500; id < 600; ++id) {
        rm.registerEquipment(id, 10);
    }
    auto start_map = std::chrono::high_resolution_clock::now();
    int found_count = 0;
    for (int i = 0; i < 50000; ++i) {
        if (rm.getEquipment(500 + (i % 100)) != nullptr) {
            ++found_count;
        }
    }
    auto end_map = std::chrono::high_resolution_clock::now();
    auto elapsed_map = std::chrono::duration_cast<std::chrono::microseconds>(end_map - start_map).count();

    std::cout << "[Benchmark] EquipmentMap (50k Hash Table Lookups): " 
              << elapsed_map << " us (Found: " << found_count << ")\n";
}

int main() {
    std::cout << "=================================================\n";
    std::cout << "        HONS CORE PERFORMANCE BENCHMARKS         \n";
    std::cout << "=================================================\n";
    benchmarkDirectory();
    benchmarkEventQueue();
    benchmarkResourceManager();
    std::cout << "=================================================\n";
    return 0;
}