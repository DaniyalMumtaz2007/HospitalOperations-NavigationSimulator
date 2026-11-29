// HospitalGraph.cpp
// Member 2 (Ayla): hospital graph + routing engine

#include "HospitalGraph.hpp"
#include <cmath>
#include <limits>
#include <algorithm>

static const double INF = std::numeric_limits<double>::infinity();

// ======================= MinHeap =======================

bool MinHeap::empty() const { return data.empty(); }

int MinHeap::size() const { return (int)data.size(); }

void MinHeap::push(double key, int node) {
    data.push_back({key, node});
    siftUp((int)data.size() - 1);
}

MinHeap::Item MinHeap::pop() {
    Item top = data.front();
    data.front() = data.back();
    data.pop_back();
    if (!data.empty()) siftDown(0);
    return top;
}

void MinHeap::siftUp(int i) {
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (data[parent].key <= data[i].key) break;
        std::swap(data[parent], data[i]);
        i = parent;
    }
}

void MinHeap::siftDown(int i) {
    int n = (int)data.size();
    while (true) {
        int left = 2 * i + 1;
        int right = 2 * i + 2;
        int smallest = i;
        if (left < n && data[left].key < data[smallest].key) smallest = left;
        if (right < n && data[right].key < data[smallest].key) smallest = right;
        if (smallest == i) break;
        std::swap(data[i], data[smallest]);
        i = smallest;
    }
}

// ======================= building =======================

int HospitalGraph::addNode(const std::string& name, double x, double y) {
    int id = (int)nodes.size();
    nodes.push_back({id, name, x, y});
    adj.push_back(std::vector<Edge>());
    nameToId[name] = id;
    return id;
}

void HospitalGraph::addEdge(int u, int v, double weight, bool bidirectional) {
    if (!validId(u) || !validId(v)) return;
    adj[u].push_back({v, weight, false});
    if (bidirectional) adj[v].push_back({u, weight, false});
}

void HospitalGraph::addCorridor(int u, int v) {
    if (!validId(u) || !validId(v)) return;
    addEdge(u, v, heuristic(u, v), true);
}

bool HospitalGraph::setCorridorBlocked(int u, int v, bool blocked) {
    if (!validId(u) || !validId(v)) return false;
    bool changed = false;
    for (Edge& e : adj[u]) {
        if (e.to == v) { e.blocked = blocked; changed = true; }
    }
    for (Edge& e : adj[v]) {
        if (e.to == u) { e.blocked = blocked; changed = true; }
    }
    return changed;
}

// ======================= lookups =======================

int HospitalGraph::nodeCount() const { return (int)nodes.size(); }

bool HospitalGraph::validId(int id) const {
    return id >= 0 && id < (int)nodes.size();
}

const GraphNode& HospitalGraph::getNode(int id) const { return nodes[id]; }

int HospitalGraph::getIdByName(const std::string& name) const {
    auto it = nameToId.find(name);
    if (it == nameToId.end()) return -1;
    return it->second;
}

const std::vector<Edge>& HospitalGraph::neighbors(int id) const { return adj[id]; }

// ======================= routing =======================

// straight-line distance between two nodes. Never bigger than the real corridor
// length as long as every edge weight >= the straight-line distance, which is
// what keeps A* optimal.
double HospitalGraph::heuristic(int a, int b) const {
    double dx = nodes[a].x - nodes[b].x;
    double dy = nodes[a].y - nodes[b].y;
    return std::sqrt(dx * dx + dy * dy);
}

PathResult HospitalGraph::buildResult(int start, int goal, const std::vector<int>& parent,
                                      const std::vector<double>& dist, int explored) const {
    PathResult res;
    res.nodesExplored = explored;
    if (dist[goal] == INF) return res;   // goal never reached

    for (int cur = goal; cur != -1; cur = parent[cur]) {
        res.path.push_back(cur);
    }
    std::reverse(res.path.begin(), res.path.end());
    res.found = (res.path.front() == start);
    res.totalCost = dist[goal];
    return res;
}

PathResult HospitalGraph::dijkstra(int start, int goal) const {
    if (!validId(start) || !validId(goal)) return PathResult();

    int n = nodeCount();
    std::vector<double> dist(n, INF);
    std::vector<int> parent(n, -1);
    std::vector<bool> settled(n, false);
    int explored = 0;

    MinHeap heap;
    dist[start] = 0;
    heap.push(0, start);

    while (!heap.empty()) {
        MinHeap::Item cur = heap.pop();
        int u = cur.node;
        if (settled[u]) continue;   // stale heap entry, a cheaper one was already used
        settled[u] = true;
        explored++;
        if (u == goal) break;

        for (const Edge& e : adj[u]) {
            if (e.blocked || settled[e.to]) continue;
            double newDist = dist[u] + e.weight;
            if (newDist < dist[e.to]) {
                dist[e.to] = newDist;
                parent[e.to] = u;
                heap.push(newDist, e.to);
            }
        }
    }
    return buildResult(start, goal, parent, dist, explored);
}

PathResult HospitalGraph::aStar(int start, int goal) const {
    if (!validId(start) || !validId(goal)) return PathResult();

    int n = nodeCount();
    std::vector<double> dist(n, INF);   // g(n): cost from start so far
    std::vector<int> parent(n, -1);
    std::vector<bool> settled(n, false);
    int explored = 0;

    MinHeap heap;
    dist[start] = 0;
    heap.push(heuristic(start, goal), start);   // key = g + h

    while (!heap.empty()) {
        MinHeap::Item cur = heap.pop();
        int u = cur.node;
        if (settled[u]) continue;
        settled[u] = true;
        explored++;
        if (u == goal) break;

        for (const Edge& e : adj[u]) {
            if (e.blocked || settled[e.to]) continue;
            double newDist = dist[u] + e.weight;
            if (newDist < dist[e.to]) {
                dist[e.to] = newDist;
                parent[e.to] = u;
                heap.push(newDist + heuristic(e.to, goal), e.to);
            }
        }
    }
    return buildResult(start, goal, parent, dist, explored);
}

std::string HospitalGraph::pathToString(const PathResult& r) const {
    if (!r.found) return "(no path)";
    std::string s;
    for (size_t i = 0; i < r.path.size(); i++) {
        if (i > 0) s += " -> ";
        s += nodes[r.path[i]].name;
    }
    return s;
}