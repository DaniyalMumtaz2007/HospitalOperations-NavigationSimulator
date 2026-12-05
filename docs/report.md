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

### 2.D Central Orchestration & Directory Subsystem (Member 4: Muhammad Daniyal Choudhary)

#### 1. Mathematical Model & Component Design
The orchestration subsystem serves as the central discrete-event spine of HONS, enforcing causal chronology and facilitating low-latency location lookups across all clinical subsystems.

* **Discrete-Event Simulation (DES) Core (`EventQueue`):**
  * Models time as non-decreasing integer minutes $t \in [0, 1440)$.
  * Events are defined as tuples $E = \langle t_e, p_e, \tau_e, \text{id}_e \rangle$, where $t_e$ is the timestamp, $p_e$ is the priority tie-breaker, $\tau_e$ is the event type (`PATIENT_ARRIVAL`, `BED_RELEASE`, `EQUIPMENT_DISPATCH`, etc.), and $\text{id}_e$ is the payload identifier.
  * Backed by a standard Min-Heap priority queue ordered primarily by ascending timestamp $t_e$ and secondarily by unique sequence $p_e$ to maintain strict determinism.

* **Prefix-Search Facility Directory (`Directory`):**
  * Manages clinical, operational, and topological rooms via an explicit 26-way prefix tree (Trie).
  * Each node contains an array of child pointers for case-insensitive letters $[a\text{-}z]$ and an optional record holding the room's canonical name, numeric node ID, and coordinate vector $(x, y)$.

#### 2. Theoretical Complexity Guarantees

| Operation | Data Structure | Time Complexity | Space Complexity |
| :--- | :--- | :--- | :--- |
| Event Schedule (`push`) | Min-Heap (`EventQueue`) | $\mathcal{O}(\log E)$ | $\mathcal{O}(1)$ amortized |
| Next Event (`pop`) | Min-Heap (`EventQueue`) | $\mathcal{O}(\log E)$ | $\mathcal{O}(1)$ |
| Room Registration | 26-way Trie (`Directory`) | $\mathcal{O}(L)$ | $\mathcal{O}(L \cdot \Sigma)$ worst-case |
| Prefix Search | 26-way Trie (`Directory`) | $\mathcal{O}(L + K)$ | $\mathcal{O}(K)$ for result vector |

*Where $E$ is the number of queued discrete events, $L$ is the string length of the query, $\Sigma \le 26$ is alphabet size, and $K$ is the number of descendant matches under the matching prefix subtree.*

#### 3. Inter-Subsystem Coordination Workflow
1. **Clock Progression:** The engine fetches $E_{\text{min}}$ from `EventQueue`, advances $t_{\text{current}} \leftarrow t_{E_{\text{min}}}$, and decodes the event payload.
2. **Triage Induction:** On `PATIENT_ARRIVAL`, the patient is registered, placed into `TriageEngine`'s priority structure, and assigned an immediate room destination via `Directory` lookups.
3. **Transit & Routing:** The engine invokes `HospitalGraph::findShortestPath` ($A^*$) to compute transit times between nodes, scheduling an arrival event at $t + \lceil \text{dist} / v_{\text{bot}} \rceil$.
4. **Bed & Equipment Allocation:** Queries `ResourceManager` to lock capacity across temporal intervals in the segment tree, updating equipment states from `AVAILABLE` to `IN_USE`.