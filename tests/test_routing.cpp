// test_routing.cpp
// Standalone test for HospitalGraph (Member 2: Ayla). Needs only HospitalGraph.hpp/.cpp.
// Build:  g++ -std=c++17 -Wall -Wextra -Iinclude src/HospitalGraph.cpp tests/test_routing.cpp -o test_routing
//
// Part 1: hardcoded 15-node, 3-floor hospital. Prints the cheapest route and the total
//         traversal time between two rooms on different floors, then reroutes around a
//         congested corridor.
// Part 2: the original single-floor checks (no floor argument), kept as a regression test so
//         code written before floors were added still works.

#include <iostream>
#include <iomanip>
#include <cmath>
#include <limits>
#include <string>
#include "HospitalGraph.hpp"

using namespace std;

static int failures = 0;

static void check(bool condition, const string& what) {
    cout << (condition ? "[PASS] " : "[FAIL] ") << what << "\n";
    if (!condition) failures++;
}

static bool same(double a, double b) { return fabs(a - b) < 1e-9; }

// "Entrance(F0) -> Triage(F0) -> ..."
static string pathWithFloors(const HospitalGraph& g, const PathResult& r) {
    if (!r.found) return "(no path)";
    string s;
    for (size_t i = 0; i < r.path.size(); i++) {
        if (i > 0) s += " -> ";
        const GraphNode& n = g.getNode(r.path[i]);
        s += n.name + "(F" + to_string(n.floor) + ")";
    }
    return s;
}

static int floorChanges(const HospitalGraph& g, const PathResult& r) {
    int count = 0;
    for (size_t i = 1; i < r.path.size(); i++) {
        if (g.getNode(r.path[i]).floor != g.getNode(r.path[i - 1]).floor) count++;
    }
    return count;
}

static bool usesHop(const PathResult& r, int a, int b) {
    for (size_t i = 1; i < r.path.size(); i++) {
        if ((r.path[i - 1] == a && r.path[i] == b) || (r.path[i - 1] == b && r.path[i] == a)) return true;
    }
    return false;
}

static void printRoute(const HospitalGraph& g, const string& label, const PathResult& r) {
    cout << label << ": " << pathWithFloors(g, r) << "\n";
    if (r.found) {
        cout << "    cost " << fixed << setprecision(2) << r.totalCost << " m-eq, traversal time "
             << HospitalGraph::travelTimeSeconds(r) << " s at " << HospitalGraph::DEFAULT_SPEED
             << " m/s, nodes explored " << r.nodesExplored << "\n";
    }
}

// every ordered pair: both algorithms must find a route with the same cost
static void checkAllPairs(const HospitalGraph& g, const string& when) {
    int n = g.nodeCount();
    bool allFound = true, allEqual = true, astarNotWorse = true;
    for (int s = 0; s < n; s++) {
        for (int t = 0; t < n; t++) {
            if (s == t) continue;
            PathResult d = g.dijkstra(s, t), a = g.aStar(s, t);
            if (!d.found || !a.found) { allFound = false; continue; }
            if (!same(d.totalCost, a.totalCost)) allEqual = false;
            if (a.nodesExplored > d.nodesExplored) astarNotWorse = false;
        }
    }
    check(allFound, "all " + to_string(n * (n - 1)) + " routes exist " + when);
    check(allEqual, "Dijkstra and A* agree on cost for every pair " + when);
    check(astarNotWorse, "A* never explores more nodes than Dijkstra " + when);
}

// ============================================================================
// Part 1: 15 nodes over 3 floors
// ============================================================================
static void testThreeFloorHospital() {
    cout << "===== Part 1: 15-node, 3-floor hospital =====\n\n";
    HospitalGraph g;

    // floor 0 (ground): ids 0-4
    int entrance  = g.addNode("Entrance",          0,  0, 0);
    int triage    = g.addNode("Triage",           15,  0, 0);
    int waiting   = g.addNode("Waiting_Room",     15, 12, 0);
    int pharmacy  = g.addNode("Pharmacy",         35,  0, 0);
    int elevF0    = g.addNode("Elevator_F0",      35, 12, 0);
    // floor 1: ids 5-9
    int elevF1    = g.addNode("Elevator_F1",      35, 12, 1);
    int lab       = g.addNode("Diagnostics_Lab",  15, 12, 1);
    int radiology = g.addNode("Radiology",        55, 12, 1);
    int nursesF1  = g.addNode("Nurses_Station_F1",35,  0, 1);
    int icu       = g.addNode("ICU",              55,  0, 1);
    // floor 2: ids 10-14
    int elevF2    = g.addNode("Elevator_F2",      35, 12, 2);
    int wardA     = g.addNode("Ward_A",           15, 12, 2);
    int wardB     = g.addNode("Ward_B",           55, 12, 2);
    int nursesF2  = g.addNode("Nurses_Station_F2",35,  0, 2);
    int isolation = g.addNode("Isolation_Ward",   55,  0, 2);

    // corridors, floor 0
    g.addCorridor(entrance, triage);
    g.addCorridor(triage, waiting);
    g.addCorridor(triage, pharmacy);
    g.addCorridor(waiting, elevF0);
    g.addCorridor(pharmacy, elevF0);
    // corridors, floor 1
    g.addCorridor(elevF1, lab);
    g.addCorridor(elevF1, radiology);
    g.addCorridor(elevF1, nursesF1);
    g.addCorridor(nursesF1, icu);
    g.addCorridor(radiology, icu);
    g.addCorridor(lab, nursesF1);
    // corridors, floor 2
    g.addCorridor(elevF2, wardA);
    g.addCorridor(elevF2, wardB);
    g.addCorridor(elevF2, nursesF2);
    g.addCorridor(nursesF2, isolation);
    g.addCorridor(wardB, isolation);
    g.addCorridor(wardA, nursesF2);
    // elevators: the main shaft, plus a service lift from the pharmacy up to the nurses stations
    check(g.addElevator(elevF0, elevF1), "main elevator floor 0 -> 1 added");
    check(g.addElevator(elevF1, elevF2), "main elevator floor 1 -> 2 added");
    check(g.addElevator(pharmacy, nursesF1), "service lift floor 0 -> 1 added");
    check(g.addElevator(nursesF1, nursesF2), "service lift floor 1 -> 2 added");

    check(g.nodeCount() == 15, "plan has 15 nodes");
    int perFloor[3] = {0, 0, 0};
    for (int i = 0; i < g.nodeCount(); i++) perFloor[g.getNode(i).floor]++;
    check(perFloor[0] == 5 && perFloor[1] == 5 && perFloor[2] == 5, "5 nodes on each of the 3 floors");

    // ---- the cross-floor route asked for in the spec ----
    cout << "\n--- Entrance (floor 0) to Isolation_Ward (floor 2) ---\n";
    PathResult d = g.dijkstra(entrance, isolation);
    PathResult a = g.aStar(entrance, isolation);
    printRoute(g, "Dijkstra", d);
    printRoute(g, "A*      ", a);
    check(d.found && a.found, "both algorithms find the cross-floor route");
    check(same(d.totalCost, a.totalCost), "Dijkstra and A* give the same cost");
    check(same(d.totalCost, 115.0), "cost is 115 (15 + 20 + 30 + 30 + 20) using the service lifts");
    check(same(HospitalGraph::travelTimeSeconds(d), 115.0 / 1.5), "traversal time is cost / 1.5 m/s");
    check(d.path.front() == entrance && d.path.back() == isolation, "path starts at Entrance and ends at Isolation_Ward");
    check(floorChanges(g, d) == 2, "route changes floor exactly twice (0 -> 1 -> 2)");
    // straight-line distance is 55 m, each floor change adds the elevator penalty
    check(d.totalCost >= 55.0 + 2 * HospitalGraph::ELEVATOR_PENALTY - 1e-9,
          "cost includes the elevator penalty for both floor changes");

    cout << "\n--- same-floor route for comparison: Entrance to Pharmacy ---\n";
    PathResult flat = g.dijkstra(entrance, pharmacy);
    printRoute(g, "Dijkstra", flat);
    check(same(flat.totalCost, 35.0) && floorChanges(g, flat) == 0, "same-floor route costs 35 and uses no elevator");

    // ---- congestion ----
    cout << "\n--- congestion: Triage-Pharmacy corridor becomes 5x slower ---\n";
    check(g.updateCongestion(triage, pharmacy, 5.0f), "updateCongestion accepted");
    check(same(g.getCongestion(pharmacy, triage), 5.0), "congestion applies in both directions");
    PathResult dc = g.dijkstra(entrance, isolation);
    PathResult ac = g.aStar(entrance, isolation);
    printRoute(g, "Dijkstra", dc);
    printRoute(g, "A*      ", ac);
    check(same(dc.totalCost, ac.totalCost), "Dijkstra and A* still agree under congestion");
    check(same(dc.totalCost, 139.0), "rerouted cost is 139 via the main elevator");
    check(dc.totalCost > d.totalCost, "congestion made the route more expensive");
    check(!usesHop(dc, triage, pharmacy), "route now avoids the congested corridor");

    check(g.updateCongestion(triage, pharmacy, 2.0f) && g.updateCongestion(triage, pharmacy, 3.0f),
          "congestion can be updated repeatedly");
    check(same(g.getCongestion(triage, pharmacy), 3.0), "a new factor replaces the old one, it does not stack");
    check(g.updateCongestion(triage, pharmacy, 1.0f), "factor 1.0 clears the congestion");
    PathResult back = g.dijkstra(entrance, isolation);
    check(same(back.totalCost, 115.0) && usesHop(back, triage, pharmacy), "after clearing, the original 115 route is back");

    cout << "\n--- congestion input checks ---\n";
    check(!g.updateCongestion(triage, pharmacy, 0.5f), "factor below 1.0 is rejected");
    check(!g.updateCongestion(triage, pharmacy, 0.0f), "factor 0 is rejected");
    check(!g.updateCongestion(triage, pharmacy, -2.0f), "negative factor is rejected");
    check(!g.updateCongestion(triage, pharmacy, numeric_limits<float>::quiet_NaN()), "NaN factor is rejected");
    check(!g.updateCongestion(triage, pharmacy, numeric_limits<float>::infinity()), "infinite factor is rejected");
    check(same(g.getCongestion(triage, pharmacy), 1.0), "rejected updates leave the corridor unchanged");
    check(!g.updateCongestion(entrance, isolation, 2.0f), "no corridor between those two nodes, rejected");
    check(!g.updateCongestion(-1, 3, 2.0f) && !g.updateCongestion(2, 99, 2.0f), "invalid node ids are rejected");
    check(g.getCongestion(entrance, isolation) < 0, "getCongestion reports -1 when there is no corridor");
    check(!g.addElevator(entrance, triage), "elevator between nodes on the same floor is rejected");
    check(!g.addElevator(-1, 3), "elevator with an invalid id is rejected");

    // ---- closed elevators ----
    cout << "\n--- closed elevators ---\n";
    g.setCorridorBlocked(elevF0, elevF1, true);
    PathResult viaService = g.dijkstra(entrance, icu);
    printRoute(g, "Main elevator closed, Entrance -> ICU", viaService);
    check(viaService.found && usesHop(viaService, pharmacy, nursesF1), "route falls back to the service lift");
    g.setCorridorBlocked(pharmacy, nursesF1, true);
    check(!g.dijkstra(entrance, icu).found && !g.aStar(entrance, icu).found,
          "with both floor 0 -> 1 lifts closed, floor 1 is unreachable");
    check(g.dijkstra(entrance, pharmacy).found, "floor 0 is still reachable");
    g.setCorridorBlocked(elevF0, elevF1, false);
    g.setCorridorBlocked(pharmacy, nursesF1, false);
    check(g.dijkstra(entrance, icu).found, "reopening a lift restores the route");

    // ---- every pair, clean and congested ----
    cout << "\n--- all pairs ---\n";
    checkAllPairs(g, "(no congestion)");
    g.updateCongestion(triage, waiting, 2.5f);
    g.updateCongestion(elevF0, elevF1, 4.0f);
    g.updateCongestion(nursesF1, icu, 1.5f);
    g.updateCongestion(elevF2, wardB, 3.0f);
    g.updateCongestion(pharmacy, nursesF1, 2.0f);
    checkAllPairs(g, "(with five congested corridors)");
}

// ============================================================================
// Part 2: original single-floor checks, no floor argument
// ============================================================================
static void printResult(const HospitalGraph& g, const string& label, const PathResult& r) {
    cout << label << ": " << g.pathToString(r);
    if (r.found) cout << "  | cost " << r.totalCost << " m, explored " << r.nodesExplored;
    cout << "\n";
}

static void testSingleFloorRegression() {
    cout << "\n===== Part 2: single-floor regression (floor defaults to 0) =====\n\n";
    HospitalGraph g;

    // a small made-up floor plan (x, y in metres)
    int entrance = g.addNode("Entrance",   0,  0);
    int triage   = g.addNode("Triage",    15,  0);
    int waiting  = g.addNode("Waiting",   15, 12);
    int lab      = g.addNode("Lab",       35, 12);
    int pharmacy = g.addNode("Pharmacy",  35,  0);
    int storage  = g.addNode("Storage",   55,  0);
    int icu      = g.addNode("ICU",       55, 20);
    int wardA    = g.addNode("WardA",     75,  0);
    int wardB    = g.addNode("WardB",     75, 20);
    int isolated = g.addNode("Isolated",  200, 200);   // no corridors, unreachable

    g.addCorridor(entrance, triage);
    g.addCorridor(triage, waiting);
    g.addCorridor(triage, pharmacy);
    g.addCorridor(waiting, lab);
    g.addCorridor(lab, pharmacy);
    g.addCorridor(pharmacy, storage);
    g.addCorridor(lab, icu);
    g.addCorridor(storage, icu);
    g.addCorridor(storage, wardA);
    g.addCorridor(icu, wardB);
    g.addCorridor(wardA, wardB);

    cout << "--- normal routing ---\n";
    PathResult d = g.dijkstra(entrance, wardB);
    PathResult a = g.aStar(entrance, wardB);
    printResult(g, "Dijkstra", d);
    printResult(g, "A*      ", a);
    check(d.found && a.found, "both find a path Entrance -> WardB");
    check(same(d.totalCost, a.totalCost), "Dijkstra and A* give the same cost");
    check(a.nodesExplored <= d.nodesExplored, "A* explores no more nodes than Dijkstra");
    check(fabs(d.totalCost - 88.5407) < 1e-3, "cost matches the earlier single-floor result (88.54)");

    cout << "\n--- start equals goal ---\n";
    PathResult sameNode = g.dijkstra(triage, triage);
    check(sameNode.found && sameNode.totalCost == 0 && sameNode.path.size() == 1, "path to itself has cost 0");

    cout << "\n--- closing a corridor ---\n";
    double before = d.totalCost;
    g.setCorridorBlocked(storage, wardA, true);
    g.setCorridorBlocked(icu, wardB, true);
    PathResult blocked = g.dijkstra(entrance, wardB);
    printResult(g, "Dijkstra (2 corridors closed)", blocked);
    check(!blocked.found, "WardB unreachable when both its corridors are closed");

    g.setCorridorBlocked(icu, wardB, false);
    PathResult rerouted = g.dijkstra(entrance, wardB);
    PathResult rerouted2 = g.aStar(entrance, wardB);
    printResult(g, "Dijkstra (ICU-WardB reopened)", rerouted);
    printResult(g, "A*       (ICU-WardB reopened)", rerouted2);
    check(rerouted.found && rerouted.totalCost >= before - 1e-9, "rerouted path is not cheaper than the original");
    check(same(rerouted.totalCost, rerouted2.totalCost), "Dijkstra and A* still agree after rerouting");
    g.setCorridorBlocked(storage, wardA, false);

    cout << "\n--- edge cases ---\n";
    check(!g.dijkstra(entrance, isolated).found, "unreachable node returns found = false");
    check(!g.aStar(entrance, isolated).found, "A* also reports unreachable");
    check(!g.dijkstra(-1, 3).found, "invalid start id handled");
    check(!g.aStar(2, 99).found, "invalid goal id handled");
    check(g.getIdByName("ICU") == icu, "name lookup finds ICU");
    check(g.getIdByName("Cafeteria") == -1, "unknown name returns -1");
    check(g.getNode(icu).floor == 0, "a node added without a floor is on floor 0");

    cout << "\n--- explicit weights ---\n";
    HospitalGraph h;
    int p = h.addNode("P", 0, 0), q = h.addNode("Q", 30, 40);   // 50 m apart
    h.addEdge(p, q, 10.0);   // too small, a corridor cannot be shorter than the straight line
    check(same(h.dijkstra(p, q).totalCost, 50.0), "an explicit weight below the straight line is raised to it");
    int r = h.addNode("R", 30, 41);
    h.addEdge(q, r, 7.5);
    check(same(h.dijkstra(p, r).totalCost, 57.5), "an explicit weight above the straight line is kept (50 + 7.5)");

    cout << "\n--- heap order ---\n";
    MinHeap heap;
    double keys[] = {5, 1, 9, 3, 7, 2, 8};
    for (double k : keys) heap.push(k, 0);
    bool sorted = true;
    double last = -1;
    while (!heap.empty()) {
        double k = heap.pop().key;
        if (k < last) sorted = false;
        last = k;
    }
    check(sorted, "heap pops keys in ascending order");
}

int main() {
    testThreeFloorHospital();
    testSingleFloorRegression();

    cout << "\n" << (failures == 0 ? "All tests passed." : "Some tests FAILED.") << "\n";
    cout << "Failures: " << failures << "\n";
    return failures;
}
