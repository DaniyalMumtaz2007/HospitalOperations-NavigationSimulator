// HospitalGraph.hpp
// Hospital graph + routing engine for HONS (Member 2: Ayla)
//
// The hospital is a weighted graph:
//   node = a place (entrance, triage, ward, pharmacy ...)
//   edge = a corridor between two places, weight = walking distance in metres
// Delivery bots ask this module for the cheapest path between two places.

#ifndef HOSPITAL_GRAPH_HPP
#define HOSPITAL_GRAPH_HPP

#include <string>
#include <vector>
#include <unordered_map>

// one corridor leaving a node
struct Edge {
    int to;          // node id at the other end
    double weight;   // distance / travel cost
    bool blocked;    // true when the corridor is closed (stress testing)
};

// one place in the hospital
struct GraphNode {
    int id;
    std::string name;
    double x, y;     // floor-plan position, used by A* for the heuristic
};

// what a routing query gives back
struct PathResult {
    bool found = false;
    std::vector<int> path;     // node ids from start to goal (inclusive)
    double totalCost = 0.0;
    int nodesExplored = 0;     // how many nodes were settled, to compare algorithms
};

// Min-heap written by hand (no STL priority_queue), smallest key on top.
// Used by both Dijkstra and A*.
class MinHeap {
public:
    struct Item {
        double key;
        int node;
    };

    bool empty() const;
    int size() const;
    void push(double key, int node);
    Item pop();   // removes and returns the smallest item (heap must not be empty)

private:
    std::vector<Item> data;
    void siftUp(int i);
    void siftDown(int i);
};

class HospitalGraph {
public:
    // ---- building the graph ----
    int addNode(const std::string& name, double x, double y);   // returns the new id
    // corridor with an explicit weight (use for stairs, lifts, slow areas)
    void addEdge(int u, int v, double weight, bool bidirectional = true);
    // corridor whose weight is the straight-line distance between the two nodes
    void addCorridor(int u, int v);

    // ---- corridor closures (bottleneck / stress tests) ----
    bool setCorridorBlocked(int u, int v, bool blocked);   // both directions

    // ---- lookups ----
    int nodeCount() const;
    bool validId(int id) const;
    const GraphNode& getNode(int id) const;
    int getIdByName(const std::string& name) const;        // -1 if not found
    const std::vector<Edge>& neighbors(int id) const;

    // ---- routing ----
    PathResult dijkstra(int start, int goal) const;
    PathResult aStar(int start, int goal) const;

    // ---- helpers ----
    std::string pathToString(const PathResult& r) const;   // "Entrance -> Triage -> ..."

private:
    std::vector<GraphNode> nodes;
    std::vector<std::vector<Edge>> adj;                    // adjacency list
    std::unordered_map<std::string, int> nameToId;         // hash map for name lookup

    double heuristic(int a, int b) const;                  // straight-line distance
    PathResult buildResult(int start, int goal, const std::vector<int>& parent,
                           const std::vector<double>& dist, int explored) const;
};

#endif