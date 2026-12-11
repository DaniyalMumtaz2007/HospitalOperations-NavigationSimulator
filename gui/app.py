"""
Hospital Operations & Navigation Simulator (HONS) - Clinical Command Center GUI.

Interactive desktop dashboard visualizing all four HONS DSA subsystems:
  1. TriageEngine    - Two-lane intake: Critical Max-Heap + Walk-In FIFO Aging Buffer
  2. HospitalGraph   - Dual-floor weighted graph + A* routing + congestion/blockage
  3. ResourceManager - 24-hour Segment Tree bed occupancy forecast + Equipment Hash Map
  4. Simulation/Dir  - Discrete-Event timeline log + Trie prefix room search + C++ trace loader

Uses only the Python standard library (tkinter).
"""

import heapq
import json
import math
import os
import random
import subprocess
import tkinter as tk
from tkinter import messagebox, ttk

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, ".."))

MAP_PATH = os.path.join(PROJECT_ROOT, "data", "hospital_map.txt")
PATIENTS_PATH = os.path.join(PROJECT_ROOT, "data", "patients.csv")
RESOURCES_PATH = os.path.join(PROJECT_ROOT, "data", "resources.txt")
TRACE_PATH = os.path.join(PROJECT_ROOT, "logs", "sim_trace.json")

# ---------------------------------------------------------------------------
# Design Tokens (Modern Clinical Dark Command Theme)
# ---------------------------------------------------------------------------
BG_ROOT = "#080F1E"
BG_SURFACE = "#0F172A"
BG_CARD = "#162238"
BG_CARD_ALT = "#1E293B"
BORDER_SUBTLE = "#293548"
TEXT_PRIMARY = "#F8FAFC"
TEXT_MUTED = "#94A3B8"
TEXT_DIM = "#64748B"

ACCENT_CYAN = "#38BDF8"
ACCENT_BLUE = "#3B82F6"
ACCENT_EMERALD = "#10B981"
ACCENT_AMBER = "#F59E0B"
ACCENT_RED = "#EF4444"
ACCENT_ORANGE = "#F97316"
ACCENT_VIOLET = "#8B5CF6"

ELEVATOR_PENALTY = 30.0
DEFAULT_BOT_SPEED = 1.5  # m/s equivalent


def clamp(val, lo, hi):
    return max(lo, min(hi, val))


def format_clock(minutes):
    m = int(minutes) % 1440
    return f"{m // 60:02d}:{m % 60:02d}"


class ModernHospitalApp(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("HONS — Hospital Operations & Navigation Simulator")
        self.geometry("1420x900")
        self.minsize(1160, 760)
        self.configure(bg=BG_ROOT)

        # Config aligned with Member 1 TriageEngine defaults
        self.aging_rate = 1
        self.promotion_threshold = 50
        self.starvation_ceiling = 60
        self.critical_cutoff = 70

        # Core simulation state
        self.nodes = {}
        self.edges = []          # list of (u, v)
        self.edge_state = {}     # (min(u,v), max(u,v)) -> {"congestion": float, "blocked": bool}
        self.adj = {}            # u -> list of (v, base_weight)

        self.bed_capacity = 20
        self.wards = []
        self.turnover_minutes = 30
        self.equipment = []      # list of dicts
        self.hourly_occupancy = [0] * 24

        self.sim_clock = 60.0    # start at 01:00 so initial cohort is active
        self.last_aged_minute = 60
        self.sim_speed = 1
        self.is_running = True

        # Two-lane triage + admitted patients
        self.heap_patients = []   # Critical / Promoted ready queue (ordered by acuity desc, arrival asc, id asc)
        self.fifo_patients = []   # Walk-in ring buffer (FIFO order)
        self.admitted_patients = []
        self.pending_arrivals = []
        self.next_patient_id = 200

        self.triage_stats = {
            "total_enqueued": 0,
            "total_critical": 0,
            "total_walkin": 0,
            "promoted_score": 0,
            "promoted_starvation": 0,
            "total_popped": 0,
            "total_discharged": 0,
            "wait_sum": 0,
            "promoted_count": 0,
            "max_wait": 0,
        }

        self.event_logs = []
        self.selected_node_id = 1
        self.hover_node_id = None
        self.node_screen_pos = {}  # canvas -> {nid: (sx, sy)}

        # AGV Autonomous Delivery Fleet
        self.bots = [
            {"id": 1, "name": "AGV-Alpha", "curr_node": 8,  "target_node": None, "path": [], "path_idx": 0,
             "progress": 0.0, "status": "IDLE", "payload": "Crash_Cart (#501)", "equip_id": 501,
             "color": "#00F5D4", "cost": 0.0, "explored": 0, "deliveries": 0},
            {"id": 2, "name": "AGV-Beta",  "curr_node": 7,  "target_node": None, "path": [], "path_idx": 0,
             "progress": 0.0, "status": "IDLE", "payload": "Emergency Plasma", "equip_id": None,
             "color": "#FDE047", "cost": 0.0, "explored": 0, "deliveries": 0},
            {"id": 3, "name": "AGV-Gamma", "curr_node": 20, "target_node": None, "path": [], "path_idx": 0,
             "progress": 0.0, "status": "IDLE", "payload": "Surgical Trays", "equip_id": None,
             "color": "#FB7185", "cost": 0.0, "explored": 0, "deliveries": 0},
        ]

        self.apply_theme()
        self.load_all_data()
        self.build_ui()
        self.refresh_all_views()
        self.after(33, self.simulation_tick)

    # =========================================================================
    # THEME
    # =========================================================================
    def apply_theme(self):
        self.style = ttk.Style()
        self.style.theme_use("clam")

        self.style.configure(".", background=BG_ROOT, foreground=TEXT_PRIMARY, font=("Segoe UI", 9))
        self.style.configure("TFrame", background=BG_ROOT)
        self.style.configure("Card.TFrame", background=BG_CARD)

        self.style.configure("TNotebook", background=BG_ROOT, borderwidth=0, tabmargins=[4, 4, 4, 0])
        self.style.configure(
            "TNotebook.Tab",
            background=BG_CARD,
            foreground=TEXT_MUTED,
            padding=[16, 8],
            font=("Segoe UI", 9, "bold"),
            borderwidth=0,
        )
        self.style.map(
            "TNotebook.Tab",
            background=[("selected", ACCENT_BLUE), ("active", BG_CARD_ALT)],
            foreground=[("selected", "#FFFFFF"), ("active", TEXT_PRIMARY)],
        )

        self.style.configure(
            "Treeview",
            background=BG_SURFACE,
            foreground=TEXT_PRIMARY,
            fieldbackground=BG_SURFACE,
            rowheight=26,
            borderwidth=0,
            font=("Segoe UI", 9),
        )
        self.style.configure(
            "Treeview.Heading",
            background=BG_CARD_ALT,
            foreground=ACCENT_CYAN,
            font=("Segoe UI", 9, "bold"),
            relief="flat",
            padding=[6, 5],
        )
        self.style.map("Treeview", background=[("selected", "#1D4ED8")], foreground=[("selected", "#FFFFFF")])

        self.style.configure(
            "TButton",
            background=BG_CARD_ALT,
            foreground=TEXT_PRIMARY,
            borderwidth=0,
            padding=[10, 6],
            font=("Segoe UI", 9, "bold"),
        )
        self.style.map("TButton", background=[("active", "#334155")])

        self.style.configure("Accent.TButton", background=ACCENT_BLUE, foreground="#FFFFFF", padding=[10, 6], font=("Segoe UI", 9, "bold"))
        self.style.map("Accent.TButton", background=[("active", "#2563EB")])

        self.style.configure("Success.TButton", background="#059669", foreground="#FFFFFF", padding=[10, 6], font=("Segoe UI", 9, "bold"))
        self.style.map("Success.TButton", background=[("active", "#047857")])

        self.style.configure("Warn.TButton", background="#D97706", foreground="#FFFFFF", padding=[10, 6], font=("Segoe UI", 9, "bold"))
        self.style.map("Warn.TButton", background=[("active", "#B45309")])

        self.style.configure("Danger.TButton", background="#DC2626", foreground="#FFFFFF", padding=[10, 6], font=("Segoe UI", 9, "bold"))
        self.style.map("Danger.TButton", background=[("active", "#B91C1C")])

        self.style.configure("TCombobox", fieldbackground=BG_SURFACE, background=BG_CARD_ALT, foreground=TEXT_PRIMARY, arrowcolor=ACCENT_CYAN)
        self.style.configure("TEntry", fieldbackground=BG_SURFACE, foreground=TEXT_PRIMARY, insertcolor=TEXT_PRIMARY)

    # =========================================================================
    # DATA LOADING (hospital_map.txt, patients.csv, resources.txt)
    # =========================================================================
    def load_all_data(self):
        self.nodes, self.edges, self.edge_state, self.adj = self.load_map(MAP_PATH)
        self.load_resources(RESOURCES_PATH)
        self.load_initial_patients(PATIENTS_PATH)
        self.recompute_hourly_forecast()
        self.log_event("SYSTEM", f"Loaded {len(self.nodes)} map nodes, {len(self.edges)} corridors, {len(self.equipment)} equipment units.")

    def load_map(self, path):
        nodes, edges, edge_state, adj = {}, [], {}, {}
        if os.path.exists(path):
            with open(path, "r", encoding="utf-8") as f:
                for raw in f:
                    line = raw.strip()
                    if not line or line.startswith("#"):
                        continue
                    parts = [t.strip(",") for t in line.replace(",", " ").split() if t.strip(",")]
                    if len(parts) == 4:
                        try:
                            nid = int(parts[0])
                            floor = 1 if nid <= 10 else 2
                            nodes[nid] = {"id": nid, "name": parts[1], "x": float(parts[2]), "y": float(parts[3]), "floor": floor}
                            adj[nid] = []
                        except ValueError:
                            pass
                    elif len(parts) in (2, 3):
                        try:
                            u, v = int(parts[0]), int(parts[1])
                            edges.append((u, v))
                        except ValueError:
                            pass

        if not nodes:
            fallback = [
                (0, "Ambulance_Bay", 0.0, 10.0, 1), (1, "Triage_Station", 15.0, 10.0, 1),
                (2, "Resuscitation_Bay", 15.0, 20.0, 1), (6, "Radiology_CT_MRI", 35.0, 10.0, 1),
                (9, "Central_Elevator_L1", 50.0, 10.0, 1), (11, "Central_Elevator_L2", 50.0, 10.0, 2),
                (12, "Surgical_ICU", 35.0, 20.0, 2), (18, "Ward_North_A", 65.0, 20.0, 2),
            ]
            for nid, name, x, y, fl in fallback:
                nodes[nid] = {"id": nid, "name": name, "x": x, "y": y, "floor": fl}
                adj[nid] = []
            edges = [(0, 1), (1, 2), (1, 6), (6, 9), (9, 11), (11, 12), (11, 18)]

        for u, v in edges:
            if u not in nodes or v not in nodes:
                continue
            nu, nv = nodes[u], nodes[v]
            dist = math.hypot(nu["x"] - nv["x"], nu["y"] - nv["y"])
            if nu["floor"] != nv["floor"]:
                dist += ELEVATOR_PENALTY * abs(nu["floor"] - nv["floor"])
            key = (min(u, v), max(u, v))
            edge_state[key] = {"congestion": 1.0, "blocked": False, "base_weight": dist}
            adj.setdefault(u, []).append((v, dist))
            adj.setdefault(v, []).append((u, dist))

        return nodes, edges, edge_state, adj

    def load_resources(self, path):
        self.bed_capacity = 20
        self.wards = []
        self.turnover_minutes = 30
        self.equipment = []

        if os.path.exists(path):
            in_equipment = False
            with open(path, "r", encoding="utf-8") as f:
                for raw in f:
                    line = raw.strip()
                    if not line:
                        continue
                    if line.startswith("#"):
                        if "# EQUIPMENT REGISTRY" in line:
                            in_equipment = True
                        continue
                    if line.startswith("BED_CAPACITY:"):
                        try:
                            self.bed_capacity = int(line.split(":", 1)[1].strip())
                        except ValueError:
                            pass
                    elif line.startswith("TURNOVER_MINUTES:"):
                        try:
                            self.turnover_minutes = int(line.split(":", 1)[1].strip())
                        except ValueError:
                            pass
                    elif line.startswith("WARD:"):
                        parts = [p.strip() for p in line.split(":", 1)[1].split(",")]
                        if len(parts) >= 4:
                            self.wards.append({
                                "name": parts[0],
                                "count": int(parts[1]),
                                "first_id": int(parts[2]),
                                "last_id": int(parts[3]),
                            })
                    elif in_equipment:
                        parts = [p.strip() for p in line.split(",")]
                        if len(parts) >= 4:
                            self.equipment.append({
                                "id": int(parts[0]),
                                "room_id": int(parts[1]),
                                "name": parts[2],
                                "type": parts[3],
                                "status": "AVAILABLE",
                                "bot_id": None,
                            })

        if not self.wards:
            self.wards = [
                {"name": "EMERGENCY", "count": 6, "first_id": 0, "last_id": 5},
                {"name": "ICU", "count": 4, "first_id": 6, "last_id": 9},
                {"name": "GENERAL", "count": 10, "first_id": 10, "last_id": 19},
            ]
        if not self.equipment:
            self.equipment = [
                {"id": 501, "room_id": 8, "name": "Crash_Cart", "type": "RESUSCITATION", "status": "AVAILABLE", "bot_id": None},
                {"id": 502, "room_id": 7, "name": "Portable_XRay", "type": "IMAGING", "status": "AVAILABLE", "bot_id": None},
                {"id": 503, "room_id": 6, "name": "Ventilator", "type": "LIFE_SUPPORT", "status": "IN_USE", "bot_id": None},
            ]

    def load_initial_patients(self, path):
        self.heap_patients = []
        self.fifo_patients = []
        self.admitted_patients = []
        self.pending_arrivals = []

        raw_patients = []
        if os.path.exists(path):
            with open(path, "r", encoding="utf-8") as f:
                header = True
                for line in f:
                    if header:
                        header = False
                        continue
                    parts = [x.strip() for x in line.split(",")]
                    if len(parts) >= 5:
                        pid = int(parts[0])
                        name = parts[1]
                        arr = int(parts[2])
                        acuity = clamp(int(parts[3]), 1, 100)
                        esi = clamp(int(parts[4]), 1, 5)
                        raw_patients.append((pid, name, arr, acuity, esi))

        if not raw_patients:
            raw_patients = [
                (101, "Amina Khan", 10, 95, 1),
                (102, "Bilal Ahmed", 25, 40, 4),
                (103, "Chaudhary Latif", 45, 82, 2),
                (104, "Dua Fatima", 90, 25, 5),
                (105, "Erum Sheikh", 150, 88, 2),
                (106, "Fahad Mustafa", 210, 65, 3),
            ]

        # Seed initial active world at t=60 so both lanes + beds are visibly populated
        bed_counter = 0
        for pid, name, arr, acuity, esi in raw_patients:
            target_room = self.suggest_room_for_esi(esi)
            dept = self.dept_for_room(target_room)
            if arr <= 15:
                # Already admitted to initial clinical units
                p = {
                    "id": pid, "name": name, "arrival": arr,
                    "base_score": acuity, "acuity": acuity, "esi": esi,
                    "wait": 0, "room": target_room, "dept": dept,
                    "bed_id": bed_counter, "stay_hours": 4, "status": "Admitted",
                }
                bed_counter += 1
                self.admitted_patients.append(p)
            elif arr <= 60:
                # Currently in triage intake
                self._enqueue_patient_internal(pid, name, arr, acuity, esi, target_room, dept, log=False)
                if arr == 25:
                    # Simulate prior waiting for realism
                    for bp in self.fifo_patients:
                        if bp["id"] == pid:
                            bp["wait"] = 18
                            bp["acuity"] = clamp(bp["base_score"] + 18 * self.aging_rate, 1, 100)
            else:
                self.pending_arrivals.append({
                    "id": pid, "name": name, "arrival": arr,
                    "acuity": acuity, "esi": esi, "room": target_room, "dept": dept,
                })

        # Add two realistic initial walk-ins so the FIFO Aging Buffer shows live progression right away
        self._enqueue_patient_internal(198, "Tariq Mehmood", 35, 32, 4, 3, "Waiting", log=False)
        self._enqueue_patient_internal(199, "Zoya Siddiqui", 48, 44, 3, 1, "Triage", log=False)
        for bp in self.fifo_patients:
            if bp["id"] == 198:
                bp["wait"] = 25
                bp["acuity"] = clamp(bp["base_score"] + 25 * self.aging_rate, 1, 100)
                # Note: 32 + 25 = 57 >= 50 -> keep one below threshold so user sees FIFO!
                bp["base_score"] = 22
                bp["acuity"] = clamp(22 + 25 * self.aging_rate, 1, 100)
            elif bp["id"] == 199:
                bp["wait"] = 12
                bp["base_score"] = 34
                bp["acuity"] = clamp(34 + 12 * self.aging_rate, 1, 100)

        all_ids = [p["id"] for p in self.admitted_patients + self.heap_patients + self.fifo_patients + self.pending_arrivals]
        self.next_patient_id = max(all_ids, default=199) + 1

    def suggest_room_for_esi(self, esi):
        if esi == 1 and 12 in self.nodes:
            return 12  # Surgical_ICU
        if esi == 2 and 2 in self.nodes:
            return 2   # Resuscitation_Bay
        if esi == 3 and 18 in self.nodes:
            return 18  # Ward_North_A
        if 3 in self.nodes:
            return 3   # Emergency_Waiting
        return next(iter(self.nodes), 1)

    def dept_for_room(self, room_id):
        name = self.nodes.get(room_id, {}).get("name", "Unit")
        if "ICU" in name:
            return "ICU"
        if "Trauma" in name or "Resuscitation" in name or "Operating" in name:
            return "Trauma / OR"
        if "Ward" in name or "Stepdown" in name or "Recovery" in name:
            return "Inpatient Ward"
        if "Waiting" in name or "Triage" in name:
            return "Emergency Triage"
        return "Diagnostics / Care"

    # =========================================================================
    # TRIAGE ENGINE LOGIC (Two-Lane Max-Heap + Walk-In FIFO Aging Buffer)
    # =========================================================================
    def _sort_heap(self):
        # Composite comparator: higher acuity, then earlier arrival, then lower ID
        self.heap_patients.sort(key=lambda p: (-p["acuity"], p["arrival"], p["id"]))

    def _enqueue_patient_internal(self, pid, name, arrival, acuity, esi, room, dept, lane="auto", log=True):
        acuity = clamp(acuity, 1, 100)
        is_critical = (lane == "critical") or (lane == "auto" and (acuity >= self.critical_cutoff or esi <= 2))
        self.triage_stats["total_enqueued"] += 1

        p = {
            "id": pid, "name": name, "arrival": arrival,
            "base_score": acuity, "acuity": acuity, "esi": esi,
            "wait": 0, "room": room, "dept": dept,
            "bed_id": None, "stay_hours": max(2, 6 - esi),
            "status": "Critical Heap" if is_critical else "Walk-In FIFO",
        }

        if is_critical:
            self.heap_patients.append(p)
            self._sort_heap()
            self.triage_stats["total_critical"] += 1
            if log:
                self.log_event("TRIAGE", f"Critical patient #{pid} {name} (Acuity {acuity}, ESI {esi}) -> Max-Heap")
        else:
            self.fifo_patients.append(p)
            self.triage_stats["total_walkin"] += 1
            if log:
                self.log_event("TRIAGE", f"Walk-in #{pid} {name} (Base {acuity}, ESI {esi}) -> FIFO Aging Buffer")

    def age_walkin_patients(self, delta_minutes):
        if delta_minutes <= 0 or not self.fifo_patients:
            return
        survivors = []
        for p in self.fifo_patients:
            p["wait"] += delta_minutes
            p["acuity"] = clamp(p["base_score"] + p["wait"] * self.aging_rate, 1, 100)
            by_score = p["acuity"] >= self.promotion_threshold
            by_starve = p["wait"] >= self.starvation_ceiling
            if by_score or by_starve:
                reason = "Score Threshold" if by_score else "Starvation Ceiling"
                if by_score:
                    self.triage_stats["promoted_score"] += 1
                else:
                    self.triage_stats["promoted_starvation"] += 1
                self.triage_stats["promoted_count"] += 1
                self.triage_stats["wait_sum"] += p["wait"]
                self.triage_stats["max_wait"] = max(self.triage_stats["max_wait"], p["wait"])
                p["status"] = "Promoted Heap"
                self.heap_patients.append(p)
                self.log_event("PROMOTE", f"Walk-in #{p['id']} {p['name']} promoted ({reason}) at Acuity {p['acuity']} after {p['wait']}m wait")
            else:
                survivors.append(p)
        self.fifo_patients = survivors
        self._sort_heap()

    def pop_next_patient(self):
        if not self.heap_patients:
            messagebox.showinfo("Priority Heap Empty", "No patients currently ready in the Critical Priority Heap.\nWalk-ins can be aged or flushed into the heap.")
            return
        if len(self.admitted_patients) >= self.bed_capacity:
            messagebox.showwarning("Capacity Full", f"All {self.bed_capacity} beds are currently occupied!\nDischarge a patient before admitting from the heap.")
            return

        p = self.heap_patients.pop(0)
        used_beds = {ap["bed_id"] for ap in self.admitted_patients if ap["bed_id"] is not None}
        bed_id = next((b for b in range(self.bed_capacity) if b not in used_beds), len(self.admitted_patients))
        p["bed_id"] = bed_id
        p["status"] = "Admitted"
        self.admitted_patients.append(p)
        self.triage_stats["total_popped"] += 1
        self.recompute_hourly_forecast()
        self.log_event("ADMIT", f"Doctor popped #{p['id']} {p['name']} (Acuity {p['acuity']}) -> Bed #{bed_id} ({self.nodes.get(p['room'], {}).get('name', 'Unit')})")
        self.refresh_all_views()

    def flush_fifo_buffer(self):
        if not self.fifo_patients:
            return
        count = len(self.fifo_patients)
        for p in self.fifo_patients:
            p["status"] = "Flushed Heap"
            self.heap_patients.append(p)
        self.fifo_patients = []
        self._sort_heap()
        self.log_event("TRIAGE", f"Flushed {count} walk-in patient(s) from FIFO buffer into Max-Heap.")
        self.refresh_all_views()

    # =========================================================================
    # WEIGHTED A* PATHFINDING (HospitalGraph)
    # =========================================================================
    def heuristic(self, a, b):
        na, nb = self.nodes[a], self.nodes[b]
        d = math.hypot(na["x"] - nb["x"], na["y"] - nb["y"])
        if na["floor"] != nb["floor"]:
            d += ELEVATOR_PENALTY * abs(na["floor"] - nb["floor"])
        return d

    def astar_path(self, start, goal):
        if start not in self.nodes or goal not in self.nodes:
            return [], 0.0, 0
        if start == goal:
            return [start], 0.0, 1

        pq = [(self.heuristic(start, goal), 0.0, start)]
        g_score = {start: 0.0}
        parent = {start: None}
        closed = set()
        explored = 0

        while pq:
            _, g, u = heapq.heappop(pq)
            if u in closed:
                continue
            closed.add(u)
            explored += 1
            if u == goal:
                path = []
                cur = goal
                while cur is not None:
                    path.append(cur)
                    cur = parent[cur]
                path.reverse()
                return path, g, explored

            for v, base_w in self.adj.get(u, []):
                if v in closed:
                    continue
                key = (min(u, v), max(u, v))
                st = self.edge_state.get(key, {"congestion": 1.0, "blocked": False})
                if st["blocked"]:
                    continue
                step_cost = base_w * st["congestion"]
                ng = g + step_cost
                if ng < g_score.get(v, float("inf")):
                    g_score[v] = ng
                    parent[v] = u
                    heapq.heappush(pq, (ng + self.heuristic(v, goal), ng, v))

        return [], float("inf"), explored

    # =========================================================================
    # RESOURCE / SEGMENT TREE FORECAST
    # =========================================================================
    def recompute_hourly_forecast(self):
        occ = [0] * 24
        cur_hr = int(self.sim_clock // 60) % 24
        for p in self.admitted_patients:
            stay = max(1, p.get("stay_hours", 4))
            for h in range(cur_hr, min(24, cur_hr + stay)):
                occ[h] += 1
        # Add projected demand from queued critical & walk-in patients
        queued = len(self.heap_patients) + len(self.fifo_patients)
        for h in range(cur_hr, min(24, cur_hr + 3)):
            occ[h] += min(queued, 6) if h > cur_hr else 0
        self.hourly_occupancy = occ

    def query_max_occupancy(self, left_hr, right_hr):
        if left_hr > right_hr:
            left_hr, right_hr = right_hr, left_hr
        left_hr = clamp(left_hr, 0, 23)
        right_hr = clamp(right_hr, 0, 23)
        return max(self.hourly_occupancy[left_hr:right_hr + 1])

    # =========================================================================
    # UI BUILDER
    # =========================================================================
    def build_ui(self):
        # 1. Top Command Header
        header = tk.Frame(self, bg=BG_SURFACE, padx=16, pady=10, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        header.pack(fill="x")

        title_box = tk.Frame(header, bg=BG_SURFACE)
        title_box.pack(side="left")
        tk.Label(title_box, text="HONS CLINICAL COMMAND CENTER", font=("Segoe UI", 13, "bold"), fg=ACCENT_CYAN, bg=BG_SURFACE).pack(anchor="w")
        tk.Label(title_box, text="Priority Triage Engine · Weighted A* Multi-Floor Routing · Segment Tree Capacity Forecast", font=("Segoe UI", 8), fg=TEXT_MUTED, bg=BG_SURFACE).pack(anchor="w")

        right_hdr = tk.Frame(header, bg=BG_SURFACE)
        right_hdr.pack(side="right")

        self.lbl_status_pill = tk.Label(right_hdr, text=" ● LIVE ", font=("Segoe UI", 9, "bold"), fg="#FFFFFF", bg="#059669", padx=8, pady=3)
        self.lbl_status_pill.pack(side="left", padx=(0, 12))

        self.lbl_clock = tk.Label(right_hdr, text="SIM CLOCK  01:00", font=("Consolas", 12, "bold"), fg="#FDE047", bg=BG_CARD, padx=12, pady=4)
        self.lbl_clock.pack(side="left")

        # 2. Live KPI Strip (5 cards)
        kpi_bar = tk.Frame(self, bg=BG_ROOT, padx=12, pady=8)
        kpi_bar.pack(fill="x")

        self.kpi_cards = {}
        kpi_defs = [
            ("beds", "BED OCCUPANCY", ACCENT_EMERALD),
            ("heap", "CRITICAL MAX-HEAP", ACCENT_RED),
            ("fifo", "WALK-IN FIFO BUFFER", ACCENT_AMBER),
            ("agv", "AGV FLEET (A*)", ACCENT_CYAN),
            ("peak", "24H PEAK FORECAST", ACCENT_VIOLET),
        ]
        for idx, (key, label, accent) in enumerate(kpi_defs):
            card = tk.Frame(kpi_bar, bg=BG_CARD, padx=12, pady=8, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
            card.grid(row=0, column=idx, sticky="nsew", padx=4)
            kpi_bar.grid_columnconfigure(idx, weight=1)

            tk.Frame(card, bg=accent, height=3).pack(fill="x", pady=(0, 6))
            tk.Label(card, text=label, font=("Segoe UI", 8, "bold"), fg=TEXT_MUTED, bg=BG_CARD).pack(anchor="w")
            val_lbl = tk.Label(card, text="--", font=("Segoe UI", 14, "bold"), fg=TEXT_PRIMARY, bg=BG_CARD)
            val_lbl.pack(anchor="w")
            sub_lbl = tk.Label(card, text="--", font=("Segoe UI", 8), fg=TEXT_DIM, bg=BG_CARD)
            sub_lbl.pack(anchor="w")
            self.kpi_cards[key] = (val_lbl, sub_lbl, accent)

        # 3. Main 4-Tab Notebook
        self.main_notebook = ttk.Notebook(self)
        self.main_notebook.pack(fill="both", expand=True, padx=12, pady=(0, 10))

        self.tab_map = tk.Frame(self.main_notebook, bg=BG_ROOT)
        self.tab_triage = tk.Frame(self.main_notebook, bg=BG_ROOT)
        self.tab_resources = tk.Frame(self.main_notebook, bg=BG_ROOT)
        self.tab_logs = tk.Frame(self.main_notebook, bg=BG_ROOT)

        self.main_notebook.add(self.tab_map, text="  🗺️ Multi-Floor Map & A* AGVs  ")
        self.main_notebook.add(self.tab_triage, text="  🩺 Triage Engine (Heap + FIFO Aging)  ")
        self.main_notebook.add(self.tab_resources, text="  🏥 Beds & Equipment (Segment Tree)  ")
        self.main_notebook.add(self.tab_logs, text="  📜 Directory Trie & Event Logs  ")

        self.build_map_tab()
        self.build_triage_tab()
        self.build_resources_tab()
        self.build_logs_tab()

    # ---------------- TAB 1: MAP & A* AGV LOGISTICS ----------------
    def build_map_tab(self):
        ctrl = tk.Frame(self.tab_map, bg=BG_CARD, padx=10, pady=8, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        ctrl.pack(fill="x", pady=(4, 6))

        self.btn_pause = ttk.Button(ctrl, text="⏸ Pause", width=10, command=self.toggle_pause)
        self.btn_pause.pack(side="left", padx=3)

        for spd in (1, 2, 5, 10):
            ttk.Button(ctrl, text=f"{spd}x", width=4, command=lambda s=spd: self.set_speed(s)).pack(side="left", padx=2)

        ttk.Button(ctrl, text="⏩ +15m", width=8, command=lambda: self.fast_forward_minutes(15)).pack(side="left", padx=(6, 4))
        ttk.Separator(ctrl, orient="vertical").pack(side="left", fill="y", padx=8)

        ttk.Button(ctrl, text="🤖 Dispatch AGV (A*)", style="Accent.TButton", command=self.dispatch_random_bot).pack(side="left", padx=3)
        ttk.Button(ctrl, text="🚨 Code Blue Surge", style="Danger.TButton", command=self.spawn_surge_patient).pack(side="left", padx=3)

        # Corridor stress-test controls
        ttk.Separator(ctrl, orient="vertical").pack(side="left", fill="y", padx=8)
        tk.Label(ctrl, text="Corridor:", bg=BG_CARD, fg=TEXT_MUTED, font=("Segoe UI", 8, "bold")).pack(side="left", padx=(0, 4))
        edge_opts = [f"{u} ↔ {v}" for u, v in self.edges]
        self.cb_edge = ttk.Combobox(ctrl, state="readonly", width=10, values=edge_opts)
        if edge_opts:
            self.cb_edge.current(min(3, len(edge_opts) - 1))
        self.cb_edge.pack(side="left", padx=2)
        ttk.Button(ctrl, text="🚧 Block/Open", style="Warn.TButton", command=self.toggle_selected_edge_block).pack(side="left", padx=2)
        ttk.Button(ctrl, text="🚦 Traffic 2.5x", command=self.toggle_selected_edge_congestion).pack(side="left", padx=2)

        # Body split: Left (Maps + Fleet Table) / Right (Node Inspector + Legend)
        body = tk.Frame(self.tab_map, bg=BG_ROOT)
        body.pack(fill="both", expand=True)

        left_pane = tk.Frame(body, bg=BG_ROOT)
        left_pane.pack(side="left", fill="both", expand=True)

        self.floor_notebook = ttk.Notebook(left_pane)
        self.floor_notebook.pack(fill="both", expand=True)

        self.canvas_all = tk.Canvas(self.floor_notebook, bg="#050B16", highlightthickness=0)
        self.canvas_l1 = tk.Canvas(self.floor_notebook, bg="#050B16", highlightthickness=0)
        self.canvas_l2 = tk.Canvas(self.floor_notebook, bg="#050B16", highlightthickness=0)

        self.floor_notebook.add(self.canvas_all, text="  🌐 Dual-Floor Split Topology  ")
        self.floor_notebook.add(self.canvas_l1, text="  🏢 Level 1: Emergency & Diagnostics  ")
        self.floor_notebook.add(self.canvas_l2, text="  🏥 Level 2: ICU, OR & Wards  ")

        for c, fl in ((self.canvas_all, None), (self.canvas_l1, 1), (self.canvas_l2, 2)):
            c.bind("<Button-1>", lambda e, cv=c, f=fl: self.on_canvas_click(e, cv))
            c.bind("<Motion>", lambda e, cv=c: self.on_canvas_hover(e, cv))

        # Compact AGV Fleet Telemetry Bar underneath canvas
        fleet_frame = tk.Frame(left_pane, bg=BG_CARD, padx=8, pady=6, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        fleet_frame.pack(fill="x", pady=(6, 0))
        tk.Label(fleet_frame, text="ACTIVE AGV FLEET TELEMETRY (Weighted A* Navigation)", font=("Segoe UI", 8, "bold"), fg=ACCENT_CYAN, bg=BG_CARD).pack(anchor="w", pady=(0, 4))

        fcols = ("Bot", "Status", "Current Node", "Target", "Payload", "A* Cost", "Explored", "Deliveries")
        self.tree_bots = ttk.Treeview(fleet_frame, columns=fcols, show="headings", height=3)
        for col in fcols:
            self.tree_bots.heading(col, text=col)
            w = 130 if col in ("Current Node", "Target", "Payload") else 78
            self.tree_bots.column(col, width=w, anchor="center")
        self.tree_bots.pack(fill="x")

        # Right Inspector Sidebar
        right_pane = tk.Frame(body, bg=BG_CARD, width=300, padx=12, pady=12, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        right_pane.pack(side="right", fill="y", padx=(8, 0))
        right_pane.pack_propagate(False)

        tk.Label(right_pane, text="NODE & UNIT INSPECTOR", font=("Segoe UI", 10, "bold"), fg=ACCENT_CYAN, bg=BG_CARD).pack(anchor="w")
        tk.Label(right_pane, text="Click any room on the map to inspect", font=("Segoe UI", 8), fg=TEXT_DIM, bg=BG_CARD).pack(anchor="w", pady=(0, 8))

        self.txt_inspector = tk.Text(
            right_pane, bg=BG_SURFACE, fg=TEXT_PRIMARY, font=("Consolas", 9),
            relief="flat", wrap="word", height=18, padx=8, pady=8
        )
        self.txt_inspector.pack(fill="both", expand=True)
        self.txt_inspector.config(state="disabled")

        ttk.Button(right_pane, text="🤖 Send Nearest AGV Here", style="Accent.TButton", command=self.dispatch_to_selected_node).pack(fill="x", pady=(8, 10))

        # Legend
        legend = tk.Frame(right_pane, bg=BG_CARD_ALT, padx=8, pady=8)
        legend.pack(fill="x")
        tk.Label(legend, text="MAP LEGEND", font=("Segoe UI", 8, "bold"), fg=TEXT_MUTED, bg=BG_CARD_ALT).pack(anchor="w", pady=(0, 4))
        legend_items = [
            ("#EF4444", "ICU / Trauma / OR"),
            ("#10B981", "Triage / Bay / Waiting"),
            ("#6366F1", "Inpatient Wards / Stepdown"),
            ("#F59E0B", "Elevator Core / Congested"),
            ("#06B6D4", "AGV Depot / Clean Supply"),
            ("#00F5D4", "Active A* Route & AGVs"),
        ]
        for col, txt in legend_items:
            row = tk.Frame(legend, bg=BG_CARD_ALT)
            row.pack(fill="x", pady=1)
            tk.Canvas(row, width=10, height=10, bg=col, highlightthickness=0).pack(side="left", padx=(0, 6))
            tk.Label(row, text=txt, font=("Segoe UI", 8), fg=TEXT_PRIMARY, bg=BG_CARD_ALT).pack(side="left")

    # ---------------- TAB 2: TRIAGE ENGINE (HEAP + FIFO AGING) ----------------
    def build_triage_tab(self):
        container = tk.Frame(self.tab_triage, bg=BG_ROOT, pady=6)
        container.pack(fill="both", expand=True)

        # Left Form + Controls
        left = tk.Frame(container, bg=BG_CARD, width=320, padx=14, pady=14, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        left.pack(side="left", fill="y", padx=(0, 8))
        left.pack_propagate(False)

        tk.Label(left, text="PATIENT INTAKE (TriageEngine)", font=("Segoe UI", 10, "bold"), fg=ACCENT_CYAN, bg=BG_CARD).pack(anchor="w", pady=(0, 10))

        tk.Label(left, text="Patient Full Name:", font=("Segoe UI", 8, "bold"), fg=TEXT_MUTED, bg=BG_CARD).pack(anchor="w")
        self.ent_name = ttk.Entry(left)
        self.ent_name.pack(fill="x", pady=(2, 8))
        self.ent_name.insert(0, "Zaid Khan")

        tk.Label(left, text="Acuity Score (1–100):", font=("Segoe UI", 8, "bold"), fg=TEXT_MUTED, bg=BG_CARD).pack(anchor="w")
        ac_row = tk.Frame(left, bg=BG_CARD)
        ac_row.pack(fill="x", pady=(2, 8))
        self.var_acuity = tk.IntVar(value=55)
        self.scale_acuity = tk.Scale(
            ac_row, from_=1, to=100, orient="horizontal", variable=self.var_acuity,
            bg=BG_CARD, fg=TEXT_PRIMARY, troughcolor=BG_SURFACE, highlightthickness=0, showvalue=True
        )
        self.scale_acuity.pack(fill="x")

        tk.Label(left, text="ESI Level (1–5):", font=("Segoe UI", 8, "bold"), fg=TEXT_MUTED, bg=BG_CARD).pack(anchor="w")
        self.cb_esi = ttk.Combobox(left, state="readonly", values=[
            "1 - Resuscitation", "2 - Emergent", "3 - Urgent", "4 - Semi-Urgent", "5 - Non-Urgent"
        ])
        self.cb_esi.current(2)
        self.cb_esi.pack(fill="x", pady=(2, 8))

        tk.Label(left, text="Intake Lane:", font=("Segoe UI", 8, "bold"), fg=TEXT_MUTED, bg=BG_CARD).pack(anchor="w")
        self.cb_lane = ttk.Combobox(left, state="readonly", values=[
            "Auto (Acuity >= 70 or ESI <= 2 -> Critical)",
            "Critical Lane (enqueueCritical -> Max-Heap)",
            "Walk-In Lane (enqueueWalkIn -> FIFO Aging)"
        ])
        self.cb_lane.current(0)
        self.cb_lane.pack(fill="x", pady=(2, 8))

        tk.Label(left, text="Target Unit:", font=("Segoe UI", 8, "bold"), fg=TEXT_MUTED, bg=BG_CARD).pack(anchor="w")
        dest_vals = [f"{nid}: L{d['floor']} - {d['name']}" for nid, d in sorted(self.nodes.items())]
        self.cb_room = ttk.Combobox(left, state="readonly", values=dest_vals)
        if dest_vals:
            self.cb_room.current(min(1, len(dest_vals) - 1))
        self.cb_room.pack(fill="x", pady=(2, 12))

        ttk.Button(left, text="➕ Enqueue Patient", style="Accent.TButton", command=self.handle_admit).pack(fill="x", pady=3)
        ttk.Button(left, text="🩺 Doctor: Pop Next Urgent (popNext)", style="Success.TButton", command=self.pop_next_patient).pack(fill="x", pady=3)

        ttk.Separator(left, orient="horizontal").pack(fill="x", pady=10)
        tk.Label(left, text="LIVE OPERATIONS", font=("Segoe UI", 8, "bold"), fg=TEXT_MUTED, bg=BG_CARD).pack(anchor="w", pady=(0, 4))

        ttk.Button(left, text="⚡ Update Selected Acuity to Slider", command=self.handle_update_score).pack(fill="x", pady=2)
        ttk.Button(left, text="⏩ Age Walk-Ins (+10 min)", style="Warn.TButton", command=lambda: self.fast_forward_minutes(10)).pack(fill="x", pady=2)
        ttk.Button(left, text="📤 Flush FIFO -> Max-Heap", command=self.flush_fifo_buffer).pack(fill="x", pady=2)
        ttk.Button(left, text="🚪 Discharge / Remove Selected", style="Danger.TButton", command=self.handle_discharge).pack(fill="x", pady=2)

        # Stats summary box
        self.lbl_triage_stats = tk.Label(
            left, text="", justify="left", anchor="nw",
            font=("Consolas", 8), fg=TEXT_MUTED, bg=BG_SURFACE, padx=8, pady=8
        )
        self.lbl_triage_stats.pack(fill="both", expand=True, pady=(10, 0))

        # Right Split: Top = Critical Max-Heap, Middle = Walk-In FIFO Buffer, Bottom = Admitted
        right = tk.Frame(container, bg=BG_ROOT)
        right.pack(side="right", fill="both", expand=True)

        # 1) Critical Max-Heap Table
        heap_card = tk.Frame(right, bg=BG_CARD, padx=10, pady=8, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        heap_card.pack(fill="both", expand=True, pady=(0, 6))
        tk.Label(heap_card, text="CRITICAL PRIORITY MAX-HEAP (Ordered: Acuity ↓, Arrival ↑, ID ↑)", font=("Segoe UI", 9, "bold"), fg=ACCENT_RED, bg=BG_CARD).pack(anchor="w", pady=(0, 4))

        hcols = ("Rank", "ID", "Name", "Acuity", "ESI", "Arrival", "Waited", "Unit", "Status")
        self.tree_heap = ttk.Treeview(heap_card, columns=hcols, show="headings", height=6)
        for c in hcols:
            self.tree_heap.heading(c, text=c)
            self.tree_heap.column(c, width=115 if c in ("Name", "Unit", "Status") else 62, anchor="center")
        self.tree_heap.tag_configure("crit", foreground="#FCA5A5")
        self.tree_heap.tag_configure("high", foreground="#FDBA74")
        self.tree_heap.tag_configure("prom", foreground="#6EE7B7")
        self.tree_heap.pack(fill="both", expand=True)

        # 2) Walk-In FIFO Aging Ring Buffer Table
        fifo_card = tk.Frame(right, bg=BG_CARD, padx=10, pady=8, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        fifo_card.pack(fill="both", expand=True, pady=(0, 6))
        tk.Label(
            fifo_card,
            text=f"WALK-IN FIFO RING BUFFER (Aging +{self.aging_rate}/min · Promote ≥ {self.promotion_threshold} or Wait ≥ {self.starvation_ceiling}m)",
            font=("Segoe UI", 9, "bold"), fg=ACCENT_AMBER, bg=BG_CARD
        ).pack(anchor="w", pady=(0, 4))

        wcols = ("FIFO #", "ID", "Name", "Base", "Waited", "Live Score", "ESI", "Promotion ETA")
        self.tree_fifo = ttk.Treeview(fifo_card, columns=wcols, show="headings", height=5)
        for c in wcols:
            self.tree_fifo.heading(c, text=c)
            self.tree_fifo.column(c, width=120 if c in ("Name", "Promotion ETA") else 72, anchor="center")
        self.tree_fifo.pack(fill="both", expand=True)

        # 3) Currently Admitted Beds Table
        adm_card = tk.Frame(right, bg=BG_CARD, padx=10, pady=8, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        adm_card.pack(fill="both", expand=True)
        tk.Label(adm_card, text="ADMITTED PATIENTS IN BEDS", font=("Segoe UI", 9, "bold"), fg=ACCENT_EMERALD, bg=BG_CARD).pack(anchor="w", pady=(0, 4))

        acols = ("Bed", "ID", "Name", "Acuity", "ESI", "Department", "Unit")
        self.tree_admitted = ttk.Treeview(adm_card, columns=acols, show="headings", height=5)
        for c in acols:
            self.tree_admitted.heading(c, text=c)
            self.tree_admitted.column(c, width=125 if c in ("Name", "Department", "Unit") else 62, anchor="center")
        self.tree_admitted.pack(fill="both", expand=True)

    # ---------------- TAB 3: BEDS & EQUIPMENT (SEGMENT TREE) ----------------
    def build_resources_tab(self):
        top = tk.Frame(self.tab_resources, bg=BG_CARD, padx=12, pady=10, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        top.pack(fill="both", expand=True, pady=(6, 6))

        hdr = tk.Frame(top, bg=BG_CARD)
        hdr.pack(fill="x", pady=(0, 6))
        tk.Label(hdr, text="24-HOUR BED OCCUPANCY FORECAST (SegmentTree Max-Query)", font=("Segoe UI", 10, "bold"), fg=ACCENT_VIOLET, bg=BG_CARD).pack(side="left")

        # Interactive Segment Tree Range Query controls
        qbox = tk.Frame(hdr, bg=BG_CARD)
        qbox.pack(side="right")
        tk.Label(qbox, text="Range Query Hours:", bg=BG_CARD, fg=TEXT_MUTED, font=("Segoe UI", 8, "bold")).pack(side="left", padx=(0, 4))
        self.sp_from = tk.Spinbox(qbox, from_=0, to=23, width=3, bg=BG_SURFACE, fg=TEXT_PRIMARY, relief="flat")
        self.sp_from.delete(0, "end"); self.sp_from.insert(0, "0")
        self.sp_from.pack(side="left")
        tk.Label(qbox, text="to", bg=BG_CARD, fg=TEXT_MUTED).pack(side="left", padx=4)
        self.sp_to = tk.Spinbox(qbox, from_=0, to=23, width=3, bg=BG_SURFACE, fg=TEXT_PRIMARY, relief="flat")
        self.sp_to.delete(0, "end"); self.sp_to.insert(0, "23")
        self.sp_to.pack(side="left", padx=(0, 6))
        ttk.Button(qbox, text="Query Peak", style="Accent.TButton", command=self.run_range_query).pack(side="left")
        self.lbl_range_res = tk.Label(qbox, text="", bg=BG_CARD, fg=ACCENT_CYAN, font=("Consolas", 9, "bold"), padx=8)
        self.lbl_range_res.pack(side="left")

        self.canvas_forecast = tk.Canvas(top, bg="#070D1C", height=230, highlightthickness=0)
        self.canvas_forecast.pack(fill="both", expand=True)

        # Ward summary strip
        self.ward_strip = tk.Frame(top, bg=BG_CARD)
        self.ward_strip.pack(fill="x", pady=(6, 0))
        for w in self.wards:
            lbl = tk.Label(
                self.ward_strip,
                text=f"  {w['name']}: {w['count']} beds (IDs {w['first_id']}–{w['last_id']})  ",
                bg=BG_CARD_ALT, fg=TEXT_PRIMARY, font=("Segoe UI", 8, "bold"), padx=6, pady=4
            )
            lbl.pack(side="left", padx=4)
        tk.Label(
            self.ward_strip, text=f"  Turnover Buffer: {self.turnover_minutes} min  ",
            bg=BG_CARD_ALT, fg=ACCENT_AMBER, font=("Segoe UI", 8, "bold"), padx=6, pady=4
        ).pack(side="right", padx=4)

        # Bottom: Equipment Registry Hash Map
        bot = tk.Frame(self.tab_resources, bg=BG_CARD, padx=12, pady=10, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        bot.pack(fill="both", expand=True)

        ehdr = tk.Frame(bot, bg=BG_CARD)
        ehdr.pack(fill="x", pady=(0, 6))
        tk.Label(ehdr, text="MOBILE EQUIPMENT REGISTRY (Chained Hash Map · O(1) Lookup)", font=("Segoe UI", 10, "bold"), fg=ACCENT_CYAN, bg=BG_CARD).pack(side="left")
        ttk.Button(ehdr, text="🤖 Dispatch Selected Equipment to Inspected Room", style="Accent.TButton", command=self.dispatch_selected_equipment).pack(side="right", padx=4)
        ttk.Button(ehdr, text="🔧 Toggle Maintenance / Available", command=self.toggle_equipment_status).pack(side="right", padx=4)

        ecols = ("Equip ID", "Name", "Type", "Status", "Current Room", "Assigned AGV")
        self.tree_equip = ttk.Treeview(bot, columns=ecols, show="headings", height=8)
        for c in ecols:
            self.tree_equip.heading(c, text=c)
            self.tree_equip.column(c, width=140 if c in ("Name", "Current Room", "Type") else 90, anchor="center")
        self.tree_equip.tag_configure("AVAILABLE", foreground="#6EE7B7")
        self.tree_equip.tag_configure("IN_TRANSIT", foreground="#FDE047")
        self.tree_equip.tag_configure("IN_USE", foreground="#93C5FD")
        self.tree_equip.tag_configure("MAINTENANCE", foreground="#FCA5A5")
        self.tree_equip.pack(fill="both", expand=True)

    # ---------------- TAB 4: DIRECTORY TRIE & EVENT LOGS ----------------
    def build_logs_tab(self):
        split = tk.Frame(self.tab_logs, bg=BG_ROOT, pady=6)
        split.pack(fill="both", expand=True)

        # Left: Facility Directory Prefix Search (Trie)
        left = tk.Frame(split, bg=BG_CARD, width=400, padx=12, pady=12, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        left.pack(side="left", fill="y", padx=(0, 8))
        left.pack_propagate(False)

        tk.Label(left, text="FACILITY DIRECTORY (26-Way Trie Prefix Search)", font=("Segoe UI", 10, "bold"), fg=ACCENT_CYAN, bg=BG_CARD).pack(anchor="w")
        tk.Label(left, text="Type a prefix (e.g. 'Ward', 'Oper', 'Central', 'Trauma'):", font=("Segoe UI", 8), fg=TEXT_MUTED, bg=BG_CARD).pack(anchor="w", pady=(2, 6))

        self.var_search = tk.StringVar()
        self.var_search.trace_add("write", lambda *_: self.refresh_directory_search())
        ent_search = ttk.Entry(left, textvariable=self.var_search)
        ent_search.pack(fill="x", pady=(0, 8))

        dcols = ("ID", "Room / Department", "Floor", "Coords")
        self.tree_dir = ttk.Treeview(left, columns=dcols, show="headings")
        for c in dcols:
            self.tree_dir.heading(c, text=c)
            self.tree_dir.column(c, width=155 if c == "Room / Department" else 65, anchor="center")
        self.tree_dir.pack(fill="both", expand=True)
        ttk.Button(left, text="📍 Focus Selected Room on Map", style="Accent.TButton", command=self.focus_directory_room).pack(fill="x", pady=(8, 0))

        # Right: Event Log & C++ sim_trace.json Bridge
        right = tk.Frame(split, bg=BG_CARD, padx=12, pady=12, highlightthickness=1, highlightbackground=BORDER_SUBTLE)
        right.pack(side="right", fill="both", expand=True)

        lhdr = tk.Frame(right, bg=BG_CARD)
        lhdr.pack(fill="x", pady=(0, 8))
        tk.Label(lhdr, text="DISCRETE-EVENT TELEMETRY & C++ TRACE BRIDGE", font=("Segoe UI", 10, "bold"), fg=ACCENT_EMERALD, bg=BG_CARD).pack(side="left")
        ttk.Button(lhdr, text="📥 Load C++ sim_trace.json", style="Accent.TButton", command=self.load_cpp_trace).pack(side="right", padx=3)
        ttk.Button(lhdr, text="⚙ Run C++ Simulator (if built)", command=self.run_cpp_sim).pack(side="right", padx=3)

        self.txt_logs = tk.Text(
            right, bg="#070D1C", fg="#CBD5E1", font=("Consolas", 9),
            relief="flat", wrap="word", padx=10, pady=8
        )
        self.txt_logs.pack(fill="both", expand=True)
        self.txt_logs.tag_configure("TRIAGE", foreground="#FCA5A5")
        self.txt_logs.tag_configure("PROMOTE", foreground="#FCD34D")
        self.txt_logs.tag_configure("ADMIT", foreground="#6EE7B7")
        self.txt_logs.tag_configure("ROUTING", foreground="#38BDF8")
        self.txt_logs.tag_configure("SYSTEM", foreground="#A78BFA")
        self.txt_logs.config(state="disabled")

    # =========================================================================
    # EVENT HANDLERS & SIMULATION LOOP
    # =========================================================================
    def log_event(self, category, msg):
        stamp = format_clock(self.sim_clock)
        self.event_logs.append((stamp, category, msg))
        if len(self.event_logs) > 250:
            self.event_logs.pop(0)
        if hasattr(self, "txt_logs"):
            self.txt_logs.config(state="normal")
            self.txt_logs.insert("end", f"[{stamp}] ", "SYSTEM")
            self.txt_logs.insert("end", f"[{category:<7}] ", category if category in ("TRIAGE", "PROMOTE", "ADMIT", "ROUTING", "SYSTEM") else "SYSTEM")
            self.txt_logs.insert("end", f"{msg}\n")
            self.txt_logs.see("end")
            self.txt_logs.config(state="disabled")

    def toggle_pause(self):
        self.is_running = not self.is_running
        self.btn_pause.config(text="▶ Resume" if not self.is_running else "⏸ Pause")
        self.lbl_status_pill.config(
            text=" ● LIVE " if self.is_running else " ⏸ PAUSED ",
            bg="#059669" if self.is_running else "#D97706",
        )

    def set_speed(self, factor):
        self.sim_speed = factor
        self.log_event("SYSTEM", f"Simulation speed set to {factor}x")

    def fast_forward_minutes(self, mins):
        self.sim_clock += mins
        new_min = int(self.sim_clock)
        delta = new_min - self.last_aged_minute
        if delta > 0:
            self.last_aged_minute = new_min
            self.age_walkin_patients(delta)
            self.process_pending_arrivals(new_min)
        self.recompute_hourly_forecast()
        self.refresh_all_views()

    def process_pending_arrivals(self, current_min):
        remaining = []
        for pa in self.pending_arrivals:
            if pa["arrival"] <= current_min % 1440:
                self._enqueue_patient_internal(
                    pa["id"], pa["name"], pa["arrival"], pa["acuity"], pa["esi"], pa["room"], pa["dept"]
                )
            else:
                remaining.append(pa)
        self.pending_arrivals = remaining

    def dispatch_random_bot(self, target_override=None):
        idle_bots = [b for b in self.bots if b["status"] == "IDLE"]
        if not idle_bots:
            self.log_event("ROUTING", "All AGVs are currently on active missions.")
            return
        bot = random.choice(idle_bots)
        if target_override is not None and target_override != bot["curr_node"]:
            target = target_override
        else:
            valid = [nid for nid in self.nodes if nid != bot["curr_node"]]
            if not valid:
                return
            target = random.choice(valid)
        self._start_bot_route(bot, target, bot["payload"])

    def dispatch_to_selected_node(self):
        if self.selected_node_id is None:
            return
        idle_bots = [b for b in self.bots if b["status"] == "IDLE"]
        if not idle_bots:
            messagebox.showinfo("AGV Fleet Busy", "All AGVs are currently in transit.")
            return
        # Pick the bot with lowest A* cost to reach selected_node_id
        best_bot, best_cost = None, float("inf")
        for b in idle_bots:
            path, cost, _ = self.astar_path(b["curr_node"], self.selected_node_id)
            if path and cost < best_cost:
                best_bot, best_cost = b, cost
        if best_bot is None:
            messagebox.showwarning("No Path", "Selected node is unreachable due to blocked corridors!")
            return
        self._start_bot_route(best_bot, self.selected_node_id, best_bot["payload"])

    def _start_bot_route(self, bot, target, payload_label):
        path, cost, explored = self.astar_path(bot["curr_node"], target)
        if len(path) <= 1:
            if bot["curr_node"] == target:
                self.log_event("ROUTING", f"{bot['name']} is already at {self.nodes[target]['name']}.")
            else:
                self.log_event("ROUTING", f"{bot['name']} could not find a route to Node {target} (blocked).")
            return
        bot["target_node"] = target
        bot["path"] = path
        bot["path_idx"] = 0
        bot["progress"] = 0.0
        bot["status"] = "MOVING"
        bot["payload"] = payload_label
        bot["cost"] = cost
        bot["explored"] = explored
        eta_s = int(round(cost / DEFAULT_BOT_SPEED))
        self.log_event(
            "ROUTING",
            f"{bot['name']} A* route {self.nodes[bot['curr_node']]['name']} -> {self.nodes[target]['name']} "
            f"(cost {cost:.1f}m, ~{eta_s}s, {explored} nodes settled)"
        )
        self.refresh_bot_table()

    def toggle_selected_edge_block(self):
        txt = self.cb_edge.get()
        if "↔" not in txt:
            return
        u, v = [int(x.strip()) for x in txt.split("↔")]
        key = (min(u, v), max(u, v))
        st = self.edge_state[key]
        st["blocked"] = not st["blocked"]
        state_str = "BLOCKED" if st["blocked"] else "OPEN"
        self.log_event("ROUTING", f"Corridor {u} <-> {v} marked {state_str}. Active AGVs will reroute via A*.")
        self.reroute_active_bots()

    def toggle_selected_edge_congestion(self):
        txt = self.cb_edge.get()
        if "↔" not in txt:
            return
        u, v = [int(x.strip()) for x in txt.split("↔")]
        key = (min(u, v), max(u, v))
        st = self.edge_state[key]
        st["congestion"] = 2.5 if st["congestion"] < 1.5 else 1.0
        self.log_event("ROUTING", f"Corridor {u} <-> {v} congestion set to {st['congestion']:.1f}x.")
        self.reroute_active_bots()

    def reroute_active_bots(self):
        for bot in self.bots:
            if bot["status"] == "MOVING" and bot["target_node"] is not None:
                cur_node = bot["path"][bot["path_idx"]]
                path, cost, explored = self.astar_path(cur_node, bot["target_node"])
                if len(path) > 1:
                    bot["path"] = path
                    bot["path_idx"] = 0
                    bot["progress"] = 0.0
                    bot["cost"] = cost
                    bot["explored"] = explored
                else:
                    bot["status"] = "IDLE"
                    bot["path"] = []
                    bot["target_node"] = None
                    self.log_event("ROUTING", f"{bot['name']} halted: destination unreachable.")

    def spawn_surge_patient(self):
        names = ["Hamza Rauf", "Zainab Bibi", "Usman Farooq", "Sana Mir", "Ayesha Malik", "Haris Sohail", "Saad Qureshi"]
        name = random.choice(names)
        acuity = random.choice([96, 88, 76, 62, 41, 24])
        esi = 1 if acuity >= 90 else (2 if acuity >= 70 else (3 if acuity >= 50 else 4))
        room = self.suggest_room_for_esi(esi)
        pid = self.next_patient_id
        self.next_patient_id += 1
        self._enqueue_patient_internal(pid, name, int(self.sim_clock) % 1440, acuity, esi, room, self.dept_for_room(room))
        self.recompute_hourly_forecast()
        self.refresh_all_views()

    def handle_admit(self):
        name = self.ent_name.get().strip()
        if not name:
            return
        acuity = int(self.var_acuity.get())
        esi = int(self.cb_esi.get().split()[0])
        sel_room = int(self.cb_room.get().split(":")[0])
        lane_str = self.cb_lane.get()
        lane = "critical" if "Critical" in lane_str else ("walkin" if "Walk-In" in lane_str else "auto")

        pid = self.next_patient_id
        self.next_patient_id += 1
        self._enqueue_patient_internal(pid, name, int(self.sim_clock) % 1440, acuity, esi, sel_room, self.dept_for_room(sel_room), lane=lane)
        self.recompute_hourly_forecast()
        self.refresh_all_views()

    def handle_update_score(self):
        new_score = clamp(int(self.var_acuity.get()), 1, 100)
        sel_h = self.tree_heap.selection()
        if sel_h:
            pid = int(self.tree_heap.item(sel_h[0])["values"][1])
            for p in self.heap_patients:
                if p["id"] == pid:
                    p["acuity"] = new_score
                    self._sort_heap()
                    self.log_event("TRIAGE", f"Updated Heap patient #{pid} {p['name']} acuity -> {new_score}")
                    self.refresh_all_views()
                    return

        sel_f = self.tree_fifo.selection()
        if sel_f:
            pid = int(self.tree_fifo.item(sel_f[0])["values"][1])
            for idx, p in enumerate(self.fifo_patients):
                if p["id"] == pid:
                    p["base_score"] = new_score
                    p["acuity"] = clamp(p["base_score"] + p["wait"] * self.aging_rate, 1, 100)
                    if p["acuity"] >= self.promotion_threshold or p["wait"] >= self.starvation_ceiling:
                        promoted = self.fifo_patients.pop(idx)
                        promoted["status"] = "Promoted (Edit)"
                        self.heap_patients.append(promoted)
                        self._sort_heap()
                        self.triage_stats["promoted_score"] += 1
                        self.log_event("PROMOTE", f"Score edit promoted #{pid} {p['name']} -> Max-Heap (Acuity {promoted['acuity']})")
                    else:
                        self.log_event("TRIAGE", f"Updated Walk-In #{pid} base score -> {new_score} (live {p['acuity']})")
                    self.refresh_all_views()
                    return

        messagebox.showinfo("Select Patient", "Select a patient in either the Priority Max-Heap or Walk-In FIFO table first.")

    def handle_discharge(self):
        sel_a = self.tree_admitted.selection()
        if sel_a:
            pid = int(self.tree_admitted.item(sel_a[0])["values"][1])
            for i, p in enumerate(self.admitted_patients):
                if p["id"] == pid:
                    self.admitted_patients.pop(i)
                    self.triage_stats["total_discharged"] += 1
                    self.log_event("ADMIT", f"Discharged #{pid} {p['name']} (freed Bed #{p['bed_id']})")
                    self.recompute_hourly_forecast()
                    self.refresh_all_views()
                    return

        sel_h = self.tree_heap.selection()
        if sel_h:
            pid = int(self.tree_heap.item(sel_h[0])["values"][1])
            self.heap_patients = [p for p in self.heap_patients if p["id"] != pid]
            self.log_event("TRIAGE", f"Removed patient #{pid} from Critical Heap.")
            self.refresh_all_views()
            return

        sel_f = self.tree_fifo.selection()
        if sel_f:
            pid = int(self.tree_fifo.item(sel_f[0])["values"][1])
            self.fifo_patients = [p for p in self.fifo_patients if p["id"] != pid]
            self.log_event("TRIAGE", f"Removed patient #{pid} from Walk-In FIFO.")
            self.refresh_all_views()
            return

    def run_range_query(self):
        try:
            a = int(self.sp_from.get())
            b = int(self.sp_to.get())
        except ValueError:
            return
        peak = self.query_max_occupancy(a, b)
        status = "ALERT (OVER)" if peak >= self.bed_capacity else "OK (CAN ADMIT)"
        self.lbl_range_res.config(
            text=f"Max[{min(a,b):02d}..{max(a,b):02d}] = {peak}/{self.bed_capacity} ({status})",
            fg=ACCENT_RED if peak >= self.bed_capacity else ACCENT_EMERALD
        )

    def dispatch_selected_equipment(self):
        sel = self.tree_equip.selection()
        if not sel:
            messagebox.showinfo("Select Equipment", "Select an equipment row in the registry first.")
            return
        eq_id = int(self.tree_equip.item(sel[0])["values"][0])
        eq = next((e for e in self.equipment if e["id"] == eq_id), None)
        if not eq:
            return
        target = self.selected_node_id if self.selected_node_id is not None else 1
        idle_bots = [b for b in self.bots if b["status"] == "IDLE"]
        if not idle_bots:
            messagebox.showinfo("AGV Busy", "No idle AGV available right now.")
            return
        bot = idle_bots[0]
        bot["curr_node"] = eq["room_id"] if eq["room_id"] in self.nodes else bot["curr_node"]
        bot["equip_id"] = eq_id
        eq["status"] = "IN_TRANSIT"
        eq["bot_id"] = bot["id"]
        self._start_bot_route(bot, target, f"{eq['name']} (#{eq_id})")
        self.refresh_equipment_table()

    def toggle_equipment_status(self):
        sel = self.tree_equip.selection()
        if not sel:
            return
        eq_id = int(self.tree_equip.item(sel[0])["values"][0])
        eq = next((e for e in self.equipment if e["id"] == eq_id), None)
        if not eq:
            return
        eq["status"] = "MAINTENANCE" if eq["status"] != "MAINTENANCE" else "AVAILABLE"
        eq["bot_id"] = None
        self.log_event("SYSTEM", f"Equipment #{eq_id} {eq['name']} marked {eq['status']}.")
        self.refresh_equipment_table()

    def refresh_directory_search(self):
        if not hasattr(self, "tree_dir"):
            return
        prefix = self.var_search.get().strip().lower()
        for item in self.tree_dir.get_children():
            self.tree_dir.delete(item)
        for nid, nd in sorted(self.nodes.items()):
            if not prefix or nd["name"].lower().startswith(prefix) or prefix in nd["name"].lower():
                self.tree_dir.insert("", "end", values=(nid, nd["name"], f"L{nd['floor']}", f"({nd['x']:.0f}, {nd['y']:.0f})"))

    def focus_directory_room(self):
        sel = self.tree_dir.selection()
        if not sel:
            return
        nid = int(self.tree_dir.item(sel[0])["values"][0])
        self.selected_node_id = nid
        self.refresh_inspector()
        self.main_notebook.select(self.tab_map)

    def load_cpp_trace(self):
        if not os.path.exists(TRACE_PATH):
            messagebox.showinfo("Trace Not Found", f"No trace file found at:\n{TRACE_PATH}\n\nClick 'Run C++ Simulator' or run the C++ binary first.")
            return
        with open(TRACE_PATH, "r", encoding="utf-8") as f:
            data = json.load(f)
        if "bed_capacity" in data:
            self.bed_capacity = int(data["bed_capacity"])
        if "hourly_occupancy" in data and len(data["hourly_occupancy"]) == 24:
            self.hourly_occupancy = [int(x) for x in data["hourly_occupancy"]]
        if "patient_logs" in data:
            for entry in data["patient_logs"]:
                self.log_event("SYSTEM", f"[C++ Trace t={entry['time']}m] {entry['name']} (ESI {entry['esi']}): {entry['event']}")
        self.refresh_all_views()
        messagebox.showinfo("Trace Imported", f"Imported C++ simulation trace from:\n{TRACE_PATH}")

    def run_cpp_sim(self):
        candidates = [
            os.path.join(PROJECT_ROOT, "build", "hons_sim.exe"),
            os.path.join(PROJECT_ROOT, "hons_sim.exe"),
            os.path.join(PROJECT_ROOT, "hons_sim"),
        ]
        exe = next((p for p in candidates if os.path.exists(p)), None)
        if not exe:
            messagebox.showinfo(
                "Binary Not Built",
                "C++ binary hons_sim.exe was not found in build/ or root.\n"
                "Build it with:\n"
                "g++ -std=c++17 -O2 -Iinclude src/Directory.cpp src/EventQueue.cpp "
                "src/HospitalGraph.cpp src/ResourceManager.cpp src/TriageEngine.cpp "
                "src/SimulationEngine.cpp src/main.cpp -o build/hons_sim.exe"
            )
            return
        try:
            subprocess.run([exe], cwd=PROJECT_ROOT, check=True, timeout=15)
            self.load_cpp_trace()
        except Exception as exc:
            messagebox.showerror("Execution Error", str(exc))

    # =========================================================================
    # REFRESH & SIMULATION TICK
    # =========================================================================
    def refresh_all_views(self):
        self.update_kpis()
        self.refresh_triage_tables()
        self.refresh_bot_table()
        self.refresh_equipment_table()
        self.refresh_directory_search()
        self.refresh_inspector()
        self.draw_forecast_chart()

    def update_kpis(self):
        adm = len(self.admitted_patients)
        bed_pct = int(round(100 * adm / max(1, self.bed_capacity)))
        bed_col = ACCENT_RED if adm >= self.bed_capacity else (ACCENT_AMBER if bed_pct >= 80 else ACCENT_EMERALD)
        self.kpi_cards["beds"][0].config(text=f"{adm} / {self.bed_capacity}", fg=bed_col)
        self.kpi_cards["beds"][1].config(text=f"{bed_pct}% utilized · {max(0, self.bed_capacity - adm)} free")

        top_heap = f"Top: #{self.heap_patients[0]['id']} ({self.heap_patients[0]['acuity']})" if self.heap_patients else "Queue clear"
        self.kpi_cards["heap"][0].config(text=f"{len(self.heap_patients)} waiting")
        self.kpi_cards["heap"][1].config(text=top_heap)

        prom_tot = self.triage_stats["promoted_score"] + self.triage_stats["promoted_starvation"]
        self.kpi_cards["fifo"][0].config(text=f"{len(self.fifo_patients)} buffered")
        self.kpi_cards["fifo"][1].config(text=f"{prom_tot} promoted ({self.triage_stats['promoted_starvation']} starvation)")

        moving = sum(1 for b in self.bots if b["status"] == "MOVING")
        deliv = sum(b["deliveries"] for b in self.bots)
        self.kpi_cards["agv"][0].config(text=f"{moving} / {len(self.bots)} active")
        self.kpi_cards["agv"][1].config(text=f"{deliv} A* deliveries completed")

        peak = max(self.hourly_occupancy) if self.hourly_occupancy else 0
        alerts = sum(1 for x in self.hourly_occupancy if x >= self.bed_capacity)
        self.kpi_cards["peak"][0].config(text=f"{peak} / {self.bed_capacity} beds", fg=ACCENT_RED if alerts else TEXT_PRIMARY)
        self.kpi_cards["peak"][1].config(text=f"{alerts} capacity alert slot(s)" if alerts else "Within safe threshold")

    def refresh_triage_tables(self):
        for tree in (self.tree_heap, self.tree_fifo, self.tree_admitted):
            for item in tree.get_children():
                tree.delete(item)

        self._sort_heap()
        for rank, p in enumerate(self.heap_patients, start=1):
            unit = self.nodes.get(p["room"], {}).get("name", "Unit")
            tag = "crit" if p["acuity"] >= 85 else ("prom" if "Promoted" in p["status"] else "high")
            self.tree_heap.insert("", "end", tags=(tag,), values=(
                f"#{rank}", p["id"], p["name"], p["acuity"], f"ESI {p['esi']}",
                format_clock(p["arrival"]), f"{p['wait']}m", unit, p["status"]
            ))

        for idx, p in enumerate(self.fifo_patients, start=1):
            pts_left = max(0, self.promotion_threshold - p["acuity"])
            mins_score = math.ceil(pts_left / max(1, self.aging_rate))
            mins_starve = max(0, self.starvation_ceiling - p["wait"])
            eta = min(mins_score, mins_starve)
            self.tree_fifo.insert("", "end", values=(
                idx, p["id"], p["name"], p["base_score"], f"{p['wait']}m",
                f"{p['base_score']} -> {p['acuity']}", f"ESI {p['esi']}", f"~{eta} min"
            ))

        for p in sorted(self.admitted_patients, key=lambda x: (x["bed_id"] if x["bed_id"] is not None else 999)):
            unit = self.nodes.get(p["room"], {}).get("name", "Unit")
            self.tree_admitted.insert("", "end", values=(
                f"B-{p['bed_id']}", p["id"], p["name"], p["acuity"], f"ESI {p['esi']}", p["dept"], unit
            ))

        st = self.triage_stats
        avg_w = (st["wait_sum"] / st["promoted_count"]) if st["promoted_count"] else 0.0
        self.lbl_triage_stats.config(text=(
            f"ENGINE TELEMETRY\n"
            f"──────────────────────────\n"
            f"Enqueued     : {st['total_enqueued']} (C:{st['total_critical']} W:{st['total_walkin']})\n"
            f"Promoted     : {st['promoted_score']} score / {st['promoted_starvation']} starve\n"
            f"Popped->Bed  : {st['total_popped']}  Discharged: {st['total_discharged']}\n"
            f"Avg/Max Wait : {avg_w:.1f}m / {st['max_wait']}m"
        ))

    def refresh_bot_table(self):
        for item in self.tree_bots.get_children():
            self.tree_bots.delete(item)
        for b in self.bots:
            cur_name = self.nodes.get(b["curr_node"], {}).get("name", str(b["curr_node"]))
            tgt_name = self.nodes.get(b["target_node"], {}).get("name", "—") if b["target_node"] is not None else "—"
            cost_str = f"{b['cost']:.1f}m" if b["status"] == "MOVING" else "—"
            exp_str = str(b["explored"]) if b["status"] == "MOVING" else "—"
            self.tree_bots.insert("", "end", values=(
                b["name"], b["status"], cur_name, tgt_name, b["payload"], cost_str, exp_str, b["deliveries"]
            ))

    def refresh_equipment_table(self):
        for item in self.tree_equip.get_children():
            self.tree_equip.delete(item)
        for eq in sorted(self.equipment, key=lambda x: x["id"]):
            rname = self.nodes.get(eq["room_id"], {}).get("name", f"Node {eq['room_id']}")
            bot_str = f"AGV-{eq['bot_id']}" if eq["bot_id"] else "—"
            self.tree_equip.insert("", "end", tags=(eq["status"],), values=(
                eq["id"], eq["name"], eq["type"], eq["status"], f"{eq['room_id']}: {rname}", bot_str
            ))

    def refresh_inspector(self):
        nid = self.selected_node_id
        if nid not in self.nodes:
            return
        nd = self.nodes[nid]
        adm_here = [p for p in self.admitted_patients if p["room"] == nid]
        que_here = [p for p in self.heap_patients + self.fifo_patients if p["room"] == nid]
        eq_here = [e for e in self.equipment if e["room_id"] == nid]
        neighbors = self.adj.get(nid, [])

        lines = [
            f"Node ID   : {nid}",
            f"Unit Name : {nd['name']}",
            f"Floor     : Level {nd['floor']}",
            f"Position  : ({nd['x']:.1f}, {nd['y']:.1f})",
            "",
            f"Admitted Here ({len(adm_here)}):",
        ]
        for p in adm_here[:5]:
            lines.append(f"  • #{p['id']} {p['name']} (Bed {p['bed_id']})")
        if not adm_here:
            lines.append("  (none)")

        lines.append("")
        lines.append(f"Queued For Unit ({len(que_here)}):")
        for p in que_here[:4]:
            lines.append(f"  • #{p['id']} {p['name']} [Ac {p['acuity']}]")
        if not que_here:
            lines.append("  (none)")

        lines.append("")
        lines.append(f"Equipment Stationed ({len(eq_here)}):")
        for e in eq_here:
            lines.append(f"  • #{e['id']} {e['name']} [{e['status']}]")
        if not eq_here:
            lines.append("  (none)")

        lines.append("")
        lines.append("Connected Corridors:")
        for v, w in neighbors:
            key = (min(nid, v), max(nid, v))
            st = self.edge_state.get(key, {"congestion": 1.0, "blocked": False})
            flag = "BLOCKED" if st["blocked"] else f"{st['congestion']:.1f}x"
            lines.append(f"  -> {v}: {self.nodes[v]['name']} ({w:.0f}m, {flag})")

        self.txt_inspector.config(state="normal")
        self.txt_inspector.delete("1.0", "end")
        self.txt_inspector.insert("1.0", "\n".join(lines))
        self.txt_inspector.config(state="disabled")

    def simulation_tick(self):
        if self.is_running:
            self.sim_clock += 0.08 * self.sim_speed
            self.lbl_clock.config(text=f"SIM CLOCK  {format_clock(self.sim_clock)}")

            cur_min = int(self.sim_clock)
            if cur_min > self.last_aged_minute:
                delta = cur_min - self.last_aged_minute
                self.last_aged_minute = cur_min
                self.age_walkin_patients(delta)
                self.process_pending_arrivals(cur_min)
                self.recompute_hourly_forecast()
                self.refresh_all_views()

            if random.random() < 0.015 * self.sim_speed:
                self.dispatch_random_bot()

            bot_changed = False
            for bot in self.bots:
                if bot["status"] == "MOVING" and len(bot["path"]) > 1:
                    bot["progress"] += 0.045 * self.sim_speed
                    if bot["progress"] >= 1.0:
                        bot["progress"] = 0.0
                        bot["path_idx"] += 1
                        if bot["path_idx"] >= len(bot["path"]) - 1:
                            arrived_at = bot["target_node"]
                            bot["curr_node"] = arrived_at
                            bot["status"] = "IDLE"
                            bot["path"] = []
                            bot["target_node"] = None
                            bot["deliveries"] += 1
                            if bot.get("equip_id"):
                                eq = next((e for e in self.equipment if e["id"] == bot["equip_id"]), None)
                                if eq:
                                    eq["room_id"] = arrived_at
                                    eq["status"] = "IN_USE"
                                    eq["bot_id"] = None
                            self.log_event("ROUTING", f"{bot['name']} arrived at {self.nodes[arrived_at]['name']} ({bot['payload']}).")
                            bot_changed = True
                        else:
                            bot["curr_node"] = bot["path"][bot["path_idx"]]
            if bot_changed:
                self.refresh_all_views()

        # Only redraw the currently visible map canvas (saves CPU and eliminates flicker)
        active_tab = self.main_notebook.index(self.main_notebook.select())
        if active_tab == 0:
            floor_idx = self.floor_notebook.index(self.floor_notebook.select())
            if floor_idx == 0:
                self.render_dual_floor_canvas(self.canvas_all)
            elif floor_idx == 1:
                self.render_single_floor_canvas(self.canvas_l1, target_floor=1)
            else:
                self.render_single_floor_canvas(self.canvas_l2, target_floor=2)
        elif active_tab == 2:
            self.draw_forecast_chart()

        self.after(33, self.simulation_tick)

    # =========================================================================
    # CANVAS RENDERING (NO OVERLAPS, CLEAN BANDS, ACTIVE A* PATHS)
    # =========================================================================
    def on_canvas_click(self, event, canvas):
        pos_map = self.node_screen_pos.get(canvas, {})
        best_nid, best_d = None, 22.0
        for nid, (sx, sy) in pos_map.items():
            d = math.hypot(event.x - sx, event.y - sy)
            if d < best_d:
                best_d = d
                best_nid = nid
        if best_nid is not None:
            self.selected_node_id = best_nid
            self.refresh_inspector()

    def on_canvas_hover(self, event, canvas):
        pos_map = self.node_screen_pos.get(canvas, {})
        best_nid, best_d = None, 20.0
        for nid, (sx, sy) in pos_map.items():
            d = math.hypot(event.x - sx, event.y - sy)
            if d < best_d:
                best_d = d
                best_nid = nid
        self.hover_node_id = best_nid
        canvas.config(cursor="hand2" if best_nid is not None else "")

    def _occupancy_by_node(self):
        occ = {}
        for p in self.admitted_patients:
            occ[p["room"]] = occ.get(p["room"], 0) + 1
        return occ

    def render_single_floor_canvas(self, canvas, target_floor):
        canvas.delete("all")
        w, h = canvas.winfo_width(), canvas.winfo_height()
        if w < 80 or h < 80:
            return

        visible = {nid: d for nid, d in self.nodes.items() if d["floor"] == target_floor}
        if not visible:
            return

        xs = [n["x"] for n in visible.values()]
        ys = [n["y"] for n in visible.values()]
        min_x, max_x = min(xs), max(xs)
        min_y, max_y = min(ys), max(ys)
        dx = max(1.0, max_x - min_x)
        dy = max(1.0, max_y - min_y)
        pad_x, pad_y = 85, 65

        pos = {}
        for nid, d in visible.items():
            sx = pad_x + ((d["x"] - min_x) / dx) * (w - 2 * pad_x)
            sy = h - (pad_y + ((d["y"] - min_y) / dy) * (h - 2 * pad_y))
            pos[nid] = (sx, sy)

        self.node_screen_pos[canvas] = pos
        self._draw_blueprint_grid(canvas, w, h)
        banner = "LEVEL 1 · EMERGENCY, TRAUMA & DIAGNOSTIC WING" if target_floor == 1 else "LEVEL 2 · CRITICAL CARE, OR & INPATIENT PAVILION"
        canvas.create_text(18, 18, anchor="w", text=banner, fill=ACCENT_CYAN, font=("Segoe UI", 9, "bold"))
        self._draw_edges_nodes_bots(canvas, pos)

    def render_dual_floor_canvas(self, canvas):
        """
        Renders Level 1 (left band) and Level 2 (right band) cleanly separated
        so shared (x, y) coordinates like Central_Pharmacy / Clean_Supply_Room
        and Elevators L1 / L2 never overlap.
        """
        canvas.delete("all")
        w, h = canvas.winfo_width(), canvas.winfo_height()
        if w < 120 or h < 120:
            return

        self._draw_blueprint_grid(canvas, w, h)

        gap = 38
        panel_w = (w - 2 * 24 - gap) / 2.0
        top_pad, bot_pad = 54, 46
        panel_h = h - top_pad - bot_pad

        # Wing background panels
        l1_x0, l1_y0, l1_x1, l1_y1 = 24, top_pad - 24, 24 + panel_w, h - 18
        l2_x0, l2_y0, l2_x1, l2_y1 = 24 + panel_w + gap, top_pad - 24, w - 24, h - 18

        canvas.create_rectangle(l1_x0, l1_y0, l1_x1, l1_y1, fill="#0A1428", outline="#1E3A5F", width=1.5)
        canvas.create_text(l1_x0 + 12, l1_y0 + 14, anchor="w", text="LEVEL 1 · EMERGENCY & DIAGNOSTICS (Nodes 0–10)", fill=ACCENT_CYAN, font=("Segoe UI", 9, "bold"))

        canvas.create_rectangle(l2_x0, l2_y0, l2_x1, l2_y1, fill="#0A1428", outline="#1E3A5F", width=1.5)
        canvas.create_text(l2_x0 + 12, l2_y0 + 14, anchor="w", text="LEVEL 2 · SURGICAL & INPATIENT PAVILION (Nodes 11–23)", fill=ACCENT_VIOLET, font=("Segoe UI", 9, "bold"))

        pos = {}
        for floor, (bx0, bx1) in ((1, (l1_x0 + 48, l1_x1 - 48)), (2, (l2_x0 + 48, l2_x1 - 48))):
            fl_nodes = {nid: d for nid, d in self.nodes.items() if d["floor"] == floor}
            if not fl_nodes:
                continue
            xs = [n["x"] for n in fl_nodes.values()]
            ys = [n["y"] for n in fl_nodes.values()]
            min_x, max_x = min(xs), max(xs)
            min_y, max_y = min(ys), max(ys)
            dx, dy = max(1.0, max_x - min_x), max(1.0, max_y - min_y)
            by0, by1 = top_pad + 18, h - bot_pad

            for nid, d in fl_nodes.items():
                sx = bx0 + ((d["x"] - min_x) / dx) * (bx1 - bx0)
                sy = by1 - ((d["y"] - min_y) / dy) * (by1 - by0)
                pos[nid] = (sx, sy)

        self.node_screen_pos[canvas] = pos
        self._draw_edges_nodes_bots(canvas, pos)

    def _draw_blueprint_grid(self, canvas, w, h):
        step = 40
        for x in range(0, w, step):
            canvas.create_line(x, 0, x, h, fill="#0C172C", width=1)
        for y in range(0, h, step):
            canvas.create_line(0, y, w, y, fill="#0C172C", width=1)

    def _draw_edges_nodes_bots(self, canvas, pos):
        # 1. Corridors
        for u, v in self.edges:
            if u not in pos or v not in pos:
                continue
            x1, y1 = pos[u]
            x2, y2 = pos[v]
            key = (min(u, v), max(u, v))
            st = self.edge_state.get(key, {"congestion": 1.0, "blocked": False})
            is_elev = self.nodes[u]["floor"] != self.nodes[v]["floor"]

            if st["blocked"]:
                canvas.create_line(x1, y1, x2, y2, fill=ACCENT_RED, width=3, dash=(5, 4))
                mx, my = (x1 + x2) / 2, (y1 + y2) / 2
                canvas.create_oval(mx - 8, my - 8, mx + 8, my + 8, fill=ACCENT_RED, outline="#FFFFFF")
                canvas.create_text(mx, my, text="✕", fill="#FFFFFF", font=("Segoe UI", 8, "bold"))
            elif is_elev:
                canvas.create_line(x1, y1, x2, y2, fill=ACCENT_AMBER, width=3, dash=(6, 4))
                mx, my = (x1 + x2) / 2, (y1 + y2) / 2
                canvas.create_rectangle(mx - 34, my - 9, mx + 34, my + 9, fill="#1E293B", outline=ACCENT_AMBER)
                canvas.create_text(mx, my, text="ELEVATOR", fill=ACCENT_AMBER, font=("Segoe UI", 7, "bold"))
            elif st["congestion"] > 1.2:
                canvas.create_line(x1, y1, x2, y2, fill=ACCENT_ORANGE, width=3.5)
            else:
                canvas.create_line(x1, y1, x2, y2, fill="#243554", width=2.5)

        # 2. Active A* Route Overlays
        for bot in self.bots:
            if bot["status"] == "MOVING" and len(bot["path"]) > 1:
                for i in range(bot["path_idx"], len(bot["path"]) - 1):
                    a, b = bot["path"][i], bot["path"][i + 1]
                    if a in pos and b in pos:
                        canvas.create_line(*pos[a], *pos[b], fill=bot["color"], width=2.5, dash=(4, 3))

        # 3. Nodes
        occ_map = self._occupancy_by_node()
        equip_nodes = {e["room_id"] for e in self.equipment}
        for nid, (x, y) in pos.items():
            name = self.nodes[nid]["name"]
            occ = occ_map.get(nid, 0)

            if "Elevator" in name:
                fill = ACCENT_AMBER
            elif "ICU" in name or "Trauma" in name or "Resuscitation" in name or "Operating" in name:
                fill = ACCENT_RED
            elif "Triage" in name or "Bay" in name or "Waiting" in name:
                fill = ACCENT_EMERALD
            elif "Ward" in name or "Stepdown" in name or "Recovery" in name:
                fill = "#6366F1"
            elif "Depot" in name or "Supply" in name:
                fill = "#06B6D4"
            else:
                fill = ACCENT_BLUE

            r = 13
            if nid == self.selected_node_id:
                canvas.create_oval(x - r - 6, y - r - 6, x + r + 6, y + r + 6, outline="#FFFFFF", width=2)
            elif nid == self.hover_node_id:
                canvas.create_oval(x - r - 5, y - r - 5, x + r + 5, y + r + 5, outline=ACCENT_CYAN, width=1.5)

            if occ > 0:
                canvas.create_oval(x - r - 3, y - r - 3, x + r + 3, y + r + 3, outline=fill, width=1.5)

            canvas.create_oval(x - r, y - r, x + r, y + r, fill=fill, outline="#E2E8F0", width=1.4)
            canvas.create_text(x, y, text=str(nid), fill="#FFFFFF", font=("Segoe UI", 8, "bold"))

            short_name = name.replace("_", " ")
            canvas.create_text(x, y - 21, text=short_name, fill="#CBD5E1", font=("Segoe UI", 7, "bold"))

            if occ > 0:
                canvas.create_rectangle(x + 9, y - 16, x + 26, y - 4, fill="#DC2626", outline="#FFFFFF")
                canvas.create_text(x + 17.5, y - 10, text=f"+{occ}", fill="#FFFFFF", font=("Segoe UI", 7, "bold"))
            if nid in equip_nodes:
                canvas.create_oval(x - r - 2, y + 6, x - r + 5, y + 13, fill="#FDE047", outline="#0F172A")

        # 4. AGV Bots
        for bot in self.bots:
            bx = by = None
            if bot["status"] == "IDLE":
                if bot["curr_node"] in pos:
                    px, py = pos[bot["curr_node"]]
                    bx = px + (bot["id"] - 2) * 11
                    by = py + 17
            elif bot["status"] == "MOVING" and bot["path_idx"] + 1 < len(bot["path"]):
                u_id = bot["path"][bot["path_idx"]]
                v_id = bot["path"][bot["path_idx"] + 1]
                if u_id in pos and v_id in pos:
                    x1, y1 = pos[u_id]
                    x2, y2 = pos[v_id]
                    t = bot["progress"]
                    bx = x1 + t * (x2 - x1)
                    by = y1 + t * (y2 - y1)
                elif bot["curr_node"] in pos:
                    bx, by = pos[bot["curr_node"]]

            if bx is not None:
                br = 8
                canvas.create_polygon(bx, by - br, bx + br, by, bx, by + br, bx - br, by, fill=bot["color"], outline="#0F172A", width=1.5)
                canvas.create_text(bx, by + 13, text=bot["name"], fill=bot["color"], font=("Consolas", 7, "bold"))

    def draw_forecast_chart(self):
        c = self.canvas_forecast
        if not hasattr(self, "canvas_forecast"):
            return
        c.delete("all")
        w, h = c.winfo_width(), c.winfo_height()
        if w < 100 or h < 80:
            return

        pad_l, pad_r, pad_t, pad_b = 46, 20, 22, 32
        cw, ch = w - pad_l - pad_r, h - pad_t - pad_b
        max_y = max(self.bed_capacity + 4, max(self.hourly_occupancy, default=1) + 2)
        cur_hr = int(self.sim_clock // 60) % 24

        # Grid lines
        for step in range(0, max_y + 1, max(1, max_y // 4)):
            yy = pad_t + ch - (step / max_y) * ch
            c.create_line(pad_l, yy, w - pad_r, yy, fill="#1E293B")
            c.create_text(pad_l - 8, yy, anchor="e", text=str(step), fill=TEXT_DIM, font=("Consolas", 8))

        # Capacity alert line
        cap_y = pad_t + ch - (self.bed_capacity / max_y) * ch
        c.create_line(pad_l, cap_y, w - pad_r, cap_y, fill=ACCENT_RED, width=1.5, dash=(5, 4))
        c.create_text(w - pad_r - 4, cap_y - 8, anchor="e", text=f"Capacity Limit ({self.bed_capacity})", fill=ACCENT_RED, font=("Segoe UI", 8, "bold"))

        bar_w = cw / 24.0
        for hr, val in enumerate(self.hourly_occupancy):
            x0 = pad_l + hr * bar_w + 3
            x1 = pad_l + (hr + 1) * bar_w - 3
            bh = (val / max_y) * ch
            y0 = pad_t + ch - bh
            y1 = pad_t + ch

            if val >= self.bed_capacity:
                col = ACCENT_RED
            elif val >= self.bed_capacity * 0.8:
                col = ACCENT_AMBER
            elif hr == cur_hr:
                col = ACCENT_CYAN
            else:
                col = ACCENT_BLUE

            c.create_rectangle(x0, y0, x1, y1, fill=col, outline="")
            if val > 0:
                c.create_text((x0 + x1) / 2, y0 - 8, text=str(val), fill=TEXT_PRIMARY, font=("Consolas", 8, "bold"))
            c.create_text((x0 + x1) / 2, y1 + 12, text=f"{hr:02d}", fill=ACCENT_CYAN if hr == cur_hr else TEXT_MUTED, font=("Consolas", 8))


if __name__ == "__main__":
    app = ModernHospitalApp()
    app.mainloop()
