#include "SimulationEngine.hpp"
#include <iostream>
#include <cmath>

SimulationEngine::SimulationEngine(int bedCapacity)
    : current_time_(0),
      next_event_id_(1),
      event_queue_(),
      directory_(),
      triage_(),
      graph_(),
      resources_(bedCapacity) {}

int SimulationEngine::getCurrentTime() const {
    return current_time_;
}

void SimulationEngine::scheduleEvent(const Event& event) {
    event_queue_.push(event);
}

bool SimulationEngine::step() {
    if (event_queue_.empty()) {
        return false;
    }

    Event event = event_queue_.pop();

    if (event.event_time > current_time_) {
        int elapsed_minutes = event.event_time - current_time_;
        triage_.agePatients(elapsed_minutes);
        current_time_ = event.event_time;
    }

    switch (event.type) {
        case EventType::PATIENT_ARRIVAL:
            handlePatientArrival(event);
            break;
        case EventType::BED_ASSIGNED:
            handleBedAssigned(event);
            break;
        case EventType::EQUIPMENT_DISPATCH:
            handleEquipmentDispatch(event);
            break;
        case EventType::BOT_ARRIVED:
            handleBotArrived(event);
            break;
        case EventType::PATIENT_DISCHARGED:
            handlePatientDischarged(event);
            break;
    }

    return true;
}

void SimulationEngine::runUntil(int max_time) {
    while (!event_queue_.empty() && event_queue_.top().event_time <= max_time) {
        step();
    }
}

void SimulationEngine::registerPatient(const Patient& patient) {
    patient_registry_[patient.id] = patient;
}

void SimulationEngine::registerLocation(const std::string& name, int roomId, double x, double y) {
    graph_.addNode(name, x, y);
    directory_.insert(name, roomId);
}

void SimulationEngine::addCorridor(int u, int v) {
    graph_.addCorridor(u, v);
}

EventQueue& SimulationEngine::getEventQueue() { return event_queue_; }
Directory& SimulationEngine::getDirectory() { return directory_; }
TriageEngine& SimulationEngine::getTriageEngine() { return triage_; }
HospitalGraph& SimulationEngine::getGraph() { return graph_; }
resource::ResourceManager& SimulationEngine::getResourceManager() { return resources_; }

void SimulationEngine::handlePatientArrival(const Event& event) {
    auto it = patient_registry_.find(event.target_id);
    if (it == patient_registry_.end()) {
        return;
    }

    Patient& p = it->second;
    p.arrival_time = current_time_;

    if (p.acuity_score >= 70 || p.level == TriageLevel::RESUSCITATION || p.level == TriageLevel::EMERGENT) {
        triage_.enqueueCritical(p);
    } else {
        triage_.enqueueWalkIn(p);
    }

    Event bedEvent{current_time_ + 5, next_event_id_++, EventType::BED_ASSIGNED, p.id};
    scheduleEvent(bedEvent);
}

void SimulationEngine::handleBedAssigned(const Event& event) {
    int startSlot = resource::timeToSlot(current_time_);
    int endSlot = resource::timeToSlot(current_time_ + 180);

    if (startSlot == -1) startSlot = 0;
    if (endSlot == -1 || endSlot >= resource::NUM_SLOTS) endSlot = resource::NUM_SLOTS - 1;

    int bedId = resources_.admit(startSlot, endSlot);
    auto it = patient_registry_.find(event.target_id);
    if (it != patient_registry_.end()) {
        it->second.assigned_bed_id = bedId;
    }

    Event dischargeEvent{current_time_ + 180, next_event_id_++, EventType::PATIENT_DISCHARGED, event.target_id};
    scheduleEvent(dischargeEvent);
}

void SimulationEngine::handleEquipmentDispatch(const Event& event) {
    int equipmentId = event.target_id;
    const auto* record = resources_.getEquipment(equipmentId);
    if (!record) return;

    int destinationRoom = 1; 
    PathResult pathRes = graph_.aStar(record->room_node_id, destinationRoom);

    int transit_minutes = pathRes.found ? std::max(1, static_cast<int>(std::ceil(pathRes.totalCost / 60.0))) : 5;

    resources_.assignBot(equipmentId, 1);

    Event botEvent{current_time_ + transit_minutes, next_event_id_++, EventType::BOT_ARRIVED, equipmentId};
    scheduleEvent(botEvent);
}

void SimulationEngine::handleBotArrived(const Event& event) {
    int equipmentId = event.target_id;
    resources_.releaseBot(equipmentId);
    resources_.setEquipmentStatus(equipmentId, resource::EquipmentStatus::IN_USE);
    resources_.setEquipmentRoom(equipmentId, 1);
}

void SimulationEngine::handlePatientDischarged(const Event& event) {
    auto it = patient_registry_.find(event.target_id);
    if (it != patient_registry_.end() && it->second.assigned_bed_id != resource::NO_BED) {
        int currentSlot = resource::timeToSlot(current_time_);
        if (currentSlot == -1) currentSlot = 0;
        resources_.discharge(it->second.assigned_bed_id, currentSlot);
        it->second.assigned_bed_id = resource::NO_BED;
    }
}