# Hospital Operations & Navigation Simulator (HONS)
## Design & Implementation Report

### 1. System Overview & Architecture
* **Discrete-Event Simulation (DES):** Time-advancement model driving asynchronous patient triage, bot dispatches, and bed life cycles.
* **Component Layout:** Subsystem interaction across central event dispatching, routing, triage priority, and resource tracking.

### 2. Core Subsystems & Data Structures

#### A. Patient Intake & Acuity Management (Member 1: Abdul Wahid)
* **Data Structure:** Priority Queue / Custom Min-Heap.
* **Logic:** Emergency Severity Index (ESI 1–5), dynamic acuity scaling, starvation prevention.
* **Complexity:** Insertion $O(\log n)$, Extraction $O(\log n)$.

#### B. Hospital Spatial Routing (Member 2: Ayla Eman)
* **Data Structure:** Adjacency List Graph, Min-Heap for Priority Dispatches.
* **Algorithms:** Dijkstra's Algorithm vs. $A^*$ Search using Euclidean distance heuristics.
* **Complexity:** Time $O((V + E) \log V)$, Space $O(V + E)$.

#### C. Bed & Asset Management (Member 3: Syed Hassan Ali)
* **Data Structure:** Segment Tree for hourly temporal bed occupancy; Hash Map for asset tracking.
* **Logic:** Dynamic range maximum queries across 24-hour simulation windows, equipment tracking.
* **Complexity:** Segment Tree Query $O(\log T)$, Point/Range Update $O(\log T)$, Equipment Lookup $O(1)$.

#### D. Central Orchestration & Directory (Member 4: Muhammad Daniyal Choudhary)
* **Data Structure:** Priority-Ordered Event Queue (Min-Heap on Timestamp), Trie for Department Lookups.
* **Logic:** Clock progression, cross-subsystem event propagation, real-time metrics logging.
* **Complexity:** Event push/pop $O(\log E)$, Trie prefix query $O(L)$ where $L$ is key length.

### 3. Empirical Benchmarks & Performance Analysis
* **Pathfinding:** Dijkstra vs. $A^*$ comparison (microseconds elapsed, nodes settled).
* **Throughput:** Average patient waiting time vs. peak occupancy.