#ifndef SIMULATION_ENGINE_HPP
#define SIMULATION_ENGINE_HPP

#include "Types.hpp"
#include "Directory.hpp"
#include "EventQueue.hpp"
#include "TriageEngine.hpp"
#include "HospitalGraph.hpp"
#include "ResourceManager.hpp"

#include <string>
#include <vector>
#include <unordered_map>
#include <iostream>

class SimulationEngine {
public:
    explicit SimulationEngine(int bedCapacity = 50);

    // Clock and loop drivers
    int getCurrentTime() const;
    void scheduleEvent(const Event& event);
    bool step();
    void runUntil(int max_time);

    // Entity registration helpers
    void registerPatient(const Patient& patient);
    void registerLocation(const std::string& name, int roomId, double x, double y);
    void addCorridor(int u, int v);

    // Subsystem accessors
    EventQueue& getEventQueue();
    Directory& getDirectory();
    TriageEngine& getTriageEngine();
    HospitalGraph& getGraph();
    resource::ResourceManager& getResourceManager();

private:
    int current_time_;
    int next_event_id_;

    EventQueue event_queue_;
    Directory directory_;
    TriageEngine triage_;
    HospitalGraph graph_;
    resource::ResourceManager resources_;

    // Registry for entity lookups during event processing
    std::unordered_map<int, Patient> patient_registry_;

    // Internal event dispatchers
    void handlePatientArrival(const Event& event);
    void handleBedAssigned(const Event& event);
    void handleEquipmentDispatch(const Event& event);
    void handleBotArrived(const Event& event);
    void handlePatientDischarged(const Event& event);
};

#endif // SIMULATION_ENGINE_HPP