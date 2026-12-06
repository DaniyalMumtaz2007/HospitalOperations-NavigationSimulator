### Dijkstra vs A* on the expanded floor plan (Member 2: Ayla Eman)

**Setup.** `data/hospital_map.txt` holds 20 locations (ER entrance, registration, triage, resuscitation bay, waiting room, two labs, radiology, pharmacy, sterile supply, storage depot, ICU, operating theatre, nurses station, elevator, and five wards) joined by 33 two-way corridors. Coordinates are in metres and each corridor weight is the straight-line distance between its ends, so the Euclidean heuristic never overestimates. Both algorithms use the same hand-written min-heap. Measured with `tests/test_routing_benchmark.cpp`, g++ 13.3 at `-O2`, on a 2-vCPU Intel Xeon @ 2.30 GHz. "Nodes" is the number of nodes settled before the search stopped. Times are wall-clock microseconds per query, averaged over repeated queries.

**Selected routes** (20,000 queries each)

| Route | Path cost (m) | Dijkstra nodes | A* nodes | Dijkstra (us/query) | A* (us/query) |
| :--- | ---: | ---: | ---: | ---: | ---: |
| Entrance -> Isolation_Ward | 111.86 | 20 | 17 | 0.454 | 0.609 |
| Entrance -> Ward_C | 95.00 | 18 | 6 | 0.439 | 0.347 |
| Registration -> Ward_D | 96.54 | 18 | 6 | 0.434 | 0.367 |
| Blood_Lab -> Ward_C | 104.00 | 20 | 14 | 0.440 | 0.553 |
| Resus_Bay -> Isolation_Ward | 85.20 | 20 | 12 | 0.458 | 0.494 |
| Entrance -> ICU | 59.86 | 12 | 5 | 0.328 | 0.272 |

**All 380 ordered pairs** (200 sweeps for timing)

| Metric | Dijkstra | A* |
| :--- | ---: | ---: |
| Avg nodes explored | 11.00 | 4.92 |
| Avg time (us/query) | 0.354 | 0.323 |

**Observations**
* Dijkstra and A* returned the same path cost on all 380 routes, as expected for an admissible heuristic.
* A* explored 55.3% fewer nodes on average (11.00 vs 4.92) and never more than Dijkstra; it explored strictly fewer on 358 of the 380 routes.
* The wall-clock gain is small at this size: about 9% faster on average (0.323 vs 0.354 us). It is not uniform. On routes that end in the far corner of the building (Entrance -> Isolation_Ward, Blood_Lab -> Ward_C) A* still settles 14 to 17 of the 20 nodes, so it saves little work, and it was slower per query there (the heuristic adds a square root per corridor relaxation, which we did not profile separately). Run-to-run timing varied by roughly 10% across five runs; node counts are deterministic.
* At 20 nodes both algorithms finish in under a microsecond, so the choice does not affect simulation speed. The node-count reduction is the figure that should grow with a larger map.

**Reproduce** (from the repo root; the program exits non-zero if any map or routing check fails):

```
g++ -std=c++17 -O2 -Wall -Wextra -Iinclude src/Directory.cpp src/EventQueue.cpp src/HospitalGraph.cpp src/ResourceManager.cpp src/TriageEngine.cpp src/SimulationEngine.cpp tests/test_routing_benchmark.cpp -o bench_routing
./bench_routing
```
