// HospitalGraph.hpp
// Hospital graph + routing engine for HONS (Member 2: Ayla)
//
// The hospital is a weighted graph spread over one or more floors:
//   node = a place (entrance, triage, ward, pharmacy, an elevator stop ...)
//          with a position (x, y) in metres and a floor number
//   edge = a corridor between two places, or an elevator ride between two floors
// Delivery bots ask this module for the cheapest path between two places.
//
// Cost units are "metre-equivalents". A corridor costs its straight-line length, an elevator
// ride costs ELEVATOR_PENALTY for every floor it climbs (plus any sideways distance), and a
// congested corridor costs its base cost times its congestion factor.
// travelTimeSeconds() turns a path cost into seconds at a walking speed.

#ifndef HOSPITAL_GRAPH_HPP
#define HOSPITAL_GRAPH_HPP

#include <string>
#include <vector>
#include <unordered_map>

// one corridor (or elevator ride) leaving a node
struct Edge {
    int to;                    // node id at the other end
    double weight;             // base transit cost, congestion not included
    bool blocked;              // true when the corridor is closed (stress testing)
    double congestion;         // traffic multiplier, 1.0 = free flow, 2.0 = twice as slow

    Edge(int toNode, double baseWeight, bool isBlocked = false)
        : to(toNode), weight(baseWeight), blocked(isBlocked), congestion(1.0) {}

    double cost() const { return weight * congestion; }   // what the routing algorithms use
};

// one place in the hospital
struct GraphNode {
    int id;
    std::string name;
    double x, y;     // floor-plan position in metres, used by A* for the heuristic
    int floor;       // 0 = ground floor
};

// what a routing query gives back
struct PathResult {
    bool found = false;
    std::vector<int> path;     // node ids from start to goal (inclusive)
    double totalCost = 0.0;    // congestion-adjusted cost of the whole path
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
    // cost of changing floor by elevator, per floor climbed (a heavy constant on purpose, so
    // routes avoid unnecessary floor changes)
    static constexpr double ELEVATOR_PENALTY = 30.0;
    // default bot walking speed used to turn a cost into seconds
    static constexpr double DEFAULT_SPEED = 1.5;

    // ---- building the graph ----
    // floor defaults to 0, so single-floor code keeps working unchanged
    int addNode(const std::string& name, double x, double y, int floor = 0);   // returns the new id
    // corridor with an explicit weight. The weight is raised to the straight-line cost between
    // the two nodes if it is smaller, because a corridor cannot be shorter than that and A*
    // would stop being optimal otherwise
    void addEdge(int u, int v, double weight, bool bidirectional = true);
    // corridor whose weight is the straight-line distance between the two nodes. If the nodes
    // are on different floors the elevator penalty is added as well
    void addCorridor(int u, int v);
    // elevator ride between two nodes on different floors. Returns false (and adds nothing) for
    // invalid ids or nodes on the same floor
    bool addElevator(int u, int v);

    // ---- traffic and closures (bottleneck / stress tests) ----
    // Sets the traffic multiplier on the corridor between u and v, both directions. The factor
    // replaces the previous one (it does not stack), so updateCongestion(u, v, 1.0f) clears it.
    // Returns false and changes nothing if there is no such corridor, an id is invalid, or the
    // factor is below 1.0 (a corridor cannot be faster than free flow, and a smaller factor
    // would also break the A* heuristic)
    bool updateCongestion(int u, int v, float factor);
    double getCongestion(int u, int v) const;                // -1.0 if there is no such corridor
    bool setCorridorBlocked(int u, int v, bool blocked);     // both directions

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
    // traversal time in seconds for a path found by dijkstra() or aStar()
    static double travelTimeSeconds(const PathResult& r, double speed = DEFAULT_SPEED);

private:
    std::vector<GraphNode> nodes;
    std::vector<std::vector<Edge>> adj;                    // adjacency list
    std::unordered_map<std::string, int> nameToId;         // hash map for name lookup

    // A* heuristic: straight-line distance on the floor plan plus the elevator penalty for
    // every floor still to climb. It never overestimates, because every edge costs at least
    // its own straight-line length plus ELEVATOR_PENALTY for each floor it changes
    double heuristic(int a, int b) const;
    PathResult buildResult(int start, int goal, const std::vector<int>& parent,
                           const std::vector<double>& dist, int explored) const;
};

#endif
