// test_graph.cpp
// Standalone test for HospitalGraph (week 1, before the merge).
// Build:  g++ -std=c++17 -Wall test_graph.cpp HospitalGraph.cpp -o test_graph

#include <iostream>
#include <cmath>
#include "HospitalGraph.hpp"

using namespace std;

static int failures = 0;

static void check(bool condition, const string& what) {
    cout << (condition ? "[PASS] " : "[FAIL] ") << what << "\n";
    if (!condition) failures++;
}

static void printResult(const HospitalGraph& g, const string& label, const PathResult& r) {
    cout << label << ": " << g.pathToString(r);
    if (r.found) cout << "  | cost " << r.totalCost << " m, explored " << r.nodesExplored;
    cout << "\n";
}

int main() {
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
    check(fabs(d.totalCost - a.totalCost) < 1e-9, "Dijkstra and A* give the same cost");
    check(a.nodesExplored <= d.nodesExplored, "A* explores no more nodes than Dijkstra");

    cout << "\n--- start equals goal ---\n";
    PathResult same = g.dijkstra(triage, triage);
    check(same.found && same.totalCost == 0 && same.path.size() == 1, "path to itself has cost 0");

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
    check(fabs(rerouted.totalCost - rerouted2.totalCost) < 1e-9, "Dijkstra and A* still agree after rerouting");
    g.setCorridorBlocked(storage, wardA, false);

    cout << "\n--- edge cases ---\n";
    check(!g.dijkstra(entrance, isolated).found, "unreachable node returns found = false");
    check(!g.aStar(entrance, isolated).found, "A* also reports unreachable");
    check(!g.dijkstra(-1, 3).found, "invalid start id handled");
    check(!g.aStar(2, 99).found, "invalid goal id handled");
    check(g.getIdByName("ICU") == icu, "name lookup finds ICU");
    check(g.getIdByName("Cafeteria") == -1, "unknown name returns -1");

    cout << "\n--- heap order ---\n";
    MinHeap h;
    double keys[] = {5, 1, 9, 3, 7, 2, 8};
    for (double k : keys) h.push(k, 0);
    bool sorted = true;
    double last = -1;
    while (!h.empty()) {
        double k = h.pop().key;
        if (k < last) sorted = false;
        last = k;
    }
    check(sorted, "heap pops keys in ascending order");

    cout << "\n" << (failures == 0 ? "All tests passed." : "Some tests FAILED.") << "\n";
    return failures;
}