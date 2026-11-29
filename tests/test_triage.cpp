// test_triage.cpp -- self-contained tests for Member 1 (TriageEngine).
//
// Build:
//   g++ -std=c++17 -O2 -Wall -Wextra -Werror -Iinclude
//       src/TriageEngine.cpp tests/test_triage.cpp -o build/test_triage
#include "../src/TriageEngine.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <functional>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Minimal harness.  CHECK is an assert that records the failure and keeps
// going (so the final "FAILURES: n" line can be printed); unlike assert it is
// never compiled out by NDEBUG.
// ---------------------------------------------------------------------------
namespace {

int g_failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            ++g_failures;                                                        \
            std::cerr << "  CHECK FAILED: " #cond "  (" __FILE__ ":" << __LINE__ \
                      << ")\n";                                                  \
        }                                                                        \
    } while (0)

template <typename Ex, typename Fn>
bool throwsAs(Fn&& fn) {
    try {
        fn();
    } catch (const Ex&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

constexpr int kNoBed = -1;

Patient makePatient(int id, int score, int arrival) {
    Patient p{};
    p.id = id;
    p.name = "P" + std::to_string(id);
    p.arrival_time = arrival;
    p.acuity_score = score;
    p.level = TriageLevel::NON_URGENT;
    p.assigned_bed_id = kNoBed;
    return p;
}

bool isNonIncreasing(const std::vector<Patient>& seq) {
    const PatientPriorityCmp higher{};
    for (std::size_t i = 1; i < seq.size(); ++i) {
        if (higher(seq[i], seq[i - 1])) return false;  // later one outranks earlier one
    }
    return true;
}

std::vector<Patient> drain(TriageEngine& engine) {
    std::vector<Patient> out;
    while (engine.hasReadyPatient()) out.push_back(engine.popNext());
    return out;
}

TriageEngine::Config makeConfig(int rate, int threshold, int ceiling, std::size_t capacity) {
    TriageEngine::Config cfg;
    cfg.aging_rate_per_minute = rate;
    cfg.promotion_threshold = threshold;
    cfg.starvation_ceiling = ceiling;
    cfg.fifo_capacity = capacity;
    return cfg;
}

// ---------------------------------------------------------------------------
// Test 1
// ---------------------------------------------------------------------------
void testRandomOrder() {
    constexpr int kPatients = 50;
    constexpr int kCriticalCutoff = 70;  // the caller's choice, not the engine's
    constexpr int kStep = 5;
    constexpr int kHorizon = 60;
    constexpr int kMinutesPerDay = 1440;

    std::mt19937 rng(42);
    std::uniform_int_distribution<int> score(1, 100);
    std::uniform_int_distribution<int> arrival(0, kMinutesPerDay - 1);

    TriageEngine engine;
    for (int id = 1; id <= kPatients; ++id) {
        const Patient p = makePatient(id, score(rng), arrival(rng));
        if (p.acuity_score >= kCriticalCutoff) engine.enqueueCritical(p);
        else engine.enqueueWalkIn(p);
    }
    CHECK(engine.totalPatients() == static_cast<std::size_t>(kPatients));

    for (int t = 0; t < kHorizon; t += kStep) engine.agePatients(kStep);
    engine.flushBuffer();
    CHECK(engine.bufferSize() == 0);
    CHECK(engine.heapSize() == static_cast<std::size_t>(kPatients));

    const std::vector<Patient> snapshot = engine.heapSnapshot();
    std::cout << "  heapSnapshot (id:acuity:arrival), highest priority first:\n";
    for (std::size_t i = 0; i < snapshot.size(); ++i) {
        std::cout << (i % 5 == 0 ? "    " : "  ") << patientIdOf(snapshot[i]) << ':'
                  << snapshot[i].acuity_score << ':' << snapshot[i].arrival_time
                  << (i % 5 == 4 ? "\n" : "");
    }
    std::cout << '\n';
    CHECK(isNonIncreasing(snapshot));
    std::cout << "  snapshot descending: " << (isNonIncreasing(snapshot) ? "yes" : "NO") << '\n';

    const std::vector<Patient> popped = drain(engine);
    CHECK(popped.size() == static_cast<std::size_t>(kPatients));
    CHECK(isNonIncreasing(popped));
    bool same_as_snapshot = popped.size() == snapshot.size();
    for (std::size_t i = 0; same_as_snapshot && i < popped.size(); ++i) {
        same_as_snapshot = patientIdOf(popped[i]) == patientIdOf(snapshot[i]);
    }
    CHECK(same_as_snapshot);
    CHECK(engine.empty());
}

// ---------------------------------------------------------------------------
// Test 2
// ---------------------------------------------------------------------------
void testTieBreaking() {
    constexpr int kScore = 60;
    TriageEngine engine;
    engine.enqueueCritical(makePatient(1, kScore, 30));
    engine.enqueueCritical(makePatient(2, kScore, 10));
    engine.enqueueCritical(makePatient(3, kScore, 20));
    CHECK(engine.popNext().arrival_time == 10);
    CHECK(engine.popNext().arrival_time == 20);
    CHECK(engine.popNext().arrival_time == 30);

    constexpr int kArrival = 100;
    engine.enqueueCritical(makePatient(7, kScore, kArrival));
    engine.enqueueCritical(makePatient(3, kScore, kArrival));
    engine.enqueueCritical(makePatient(5, kScore, kArrival));
    CHECK(patientIdOf(engine.popNext()) == 3);
    CHECK(patientIdOf(engine.popNext()) == 5);
    CHECK(patientIdOf(engine.popNext()) == 7);
    CHECK(engine.empty());
}

// ---------------------------------------------------------------------------
// Test 3
// ---------------------------------------------------------------------------
void testStarvation() {
    constexpr int kBase = 10;
    constexpr int kStep = 5;
    TriageEngine engine(makeConfig(1, 80, 40, 8));
    engine.enqueueWalkIn(makePatient(1, kBase, 0));

    for (int t = 0; t < 35; t += kStep) engine.agePatients(kStep);
    CHECK(engine.bufferSize() == 1);
    CHECK(engine.heapSize() == 0);
    CHECK(engine.bufferSnapshot().at(0).acuity_score == 45);  // 10 + 35*1

    engine.agePatients(kStep);  // 40 min -> hits the ceiling
    engine.agePatients(kStep);  // 45 min total
    CHECK(engine.bufferSize() == 0);
    CHECK(engine.heapSize() == 1);
    CHECK(engine.stats().total_promoted_by_starvation == 1);
    CHECK(engine.stats().total_promoted_by_score == 0);
    CHECK(engine.stats().max_promoted_wait_minutes == 40);
    engine.dump();
    const Patient p = engine.popNext();
    CHECK(patientIdOf(p) == 1);
    CHECK(p.acuity_score == 50);  // live score frozen at promotion: 10 + 40
}

// ---------------------------------------------------------------------------
// Test 4
// ---------------------------------------------------------------------------
void testUpdateAndRemove() {
    TriageEngine engine;
    for (int id = 1; id <= 5; ++id) engine.enqueueCritical(makePatient(id, id * 10, id));

    CHECK(engine.updateScore(1, 99));
    CHECK(patientIdOf(engine.peekNext()) == 1);
    CHECK(engine.removePatient(3));
    CHECK(engine.heapSize() == 4);
    CHECK(!engine.updateScore(999, 50));
    CHECK(!engine.removePatient(999));
    CHECK(!engine.removePatient(3));  // already gone

    // FIFO side: an update that crosses the threshold promotes immediately.
    engine.enqueueWalkIn(makePatient(10, 5, 0));
    engine.enqueueWalkIn(makePatient(11, 5, 0));
    CHECK(engine.updateScore(10, 70));  // default threshold is 50
    CHECK(engine.bufferSize() == 1);
    CHECK(engine.heapSize() == 5);
    CHECK(engine.updateScore(11, 20));  // still below threshold: stays buffered
    CHECK(engine.bufferSize() == 1);
    CHECK(engine.bufferSnapshot().at(0).acuity_score == 20);
    CHECK(engine.removePatient(11));
    CHECK(engine.bufferSize() == 0);

    const std::vector<Patient> order = drain(engine);
    const std::vector<int> expected = {1, 10, 5, 4, 2};  // 99, 70, 50, 40, 20
    CHECK(order.size() == expected.size());
    for (std::size_t i = 0; i < order.size() && i < expected.size(); ++i) {
        CHECK(patientIdOf(order[i]) == expected[i]);
        CHECK(order[i].assigned_bed_id == kNoBed);  // pass-through, never touched
    }
    CHECK(engine.stats().total_removed == 2);
}

// ---------------------------------------------------------------------------
// Test 5
// ---------------------------------------------------------------------------
void testEdgeCases() {
    TriageEngine engine;
    CHECK(throwsAs<std::out_of_range>([&] { engine.popNext(); }));
    CHECK(throwsAs<std::out_of_range>([&] { (void)engine.peekNext(); }));
    CHECK(throwsAs<std::invalid_argument>([&] { engine.agePatients(-1); }));
    engine.agePatients(0);  // no-op
    CHECK(engine.empty());

    engine.enqueueCritical(makePatient(1, 200, 0));
    CHECK(engine.peekNext().acuity_score == TriageEngine::MAX_SCORE);
    engine.enqueueWalkIn(makePatient(2, -5, 0));
    CHECK(engine.bufferSnapshot().at(0).acuity_score == TriageEngine::MIN_SCORE);
    CHECK(engine.updateScore(1, -40));
    CHECK(engine.peekNext().acuity_score == TriageEngine::MIN_SCORE);

    engine.clear();
    CHECK(engine.empty());
    CHECK(engine.heapSize() == 0);
    CHECK(engine.bufferSize() == 0);
    CHECK(engine.totalPatients() == 0);
    engine.enqueueCritical(makePatient(1, 50, 0));  // ids are free again after clear()
    CHECK(engine.heapSize() == 1);

    CHECK(throwsAs<std::invalid_argument>([] { TriageEngine bad(makeConfig(-1, 50, 60, 128)); }));
    CHECK(throwsAs<std::invalid_argument>([] { TriageEngine bad(makeConfig(1, 50, 0, 128)); }));
    CHECK(throwsAs<std::invalid_argument>([] { TriageEngine bad(makeConfig(1, 50, 60, 0)); }));
    CHECK(TriageEngine(makeConfig(1, 500, 60, 128)).config().promotion_threshold == TriageEngine::MAX_SCORE);
    CHECK(TriageEngine(makeConfig(1, -3, 60, 128)).config().promotion_threshold == TriageEngine::MIN_SCORE);

    CircularQueue<int> q;
    CHECK(throwsAs<std::out_of_range>([&] { q.pop(); }));
    CHECK(throwsAs<std::out_of_range>([&] { (void)q.front(); }));
    MaxHeap<int, std::greater<int>> h;
    CHECK(throwsAs<std::out_of_range>([&] { h.pop(); }));
    CHECK(throwsAs<std::out_of_range>([&] { (void)h.peek(); }));
    CHECK(throwsAs<std::out_of_range>([&] { h.eraseAt(0); }));
}

// ---------------------------------------------------------------------------
// Test 6
// ---------------------------------------------------------------------------
void testDuplicateIds() {
    TriageEngine engine;
    engine.enqueueCritical(makePatient(1, 80, 0));
    engine.enqueueWalkIn(makePatient(2, 20, 0));

    CHECK(throwsAs<std::invalid_argument>([&] { engine.enqueueCritical(makePatient(1, 90, 5)); }));
    CHECK(throwsAs<std::invalid_argument>([&] { engine.enqueueWalkIn(makePatient(2, 30, 5)); }));
    CHECK(throwsAs<std::invalid_argument>([&] { engine.enqueueWalkIn(makePatient(1, 30, 5)); }));
    CHECK(throwsAs<std::invalid_argument>([&] { engine.enqueueCritical(makePatient(2, 90, 5)); }));
    CHECK(engine.heapSize() == 1);
    CHECK(engine.bufferSize() == 1);
    CHECK(engine.stats().total_enqueued == 2);

    engine.flushBuffer();  // id 2 now lives in the heap -- still unique
    CHECK(throwsAs<std::invalid_argument>([&] { engine.enqueueWalkIn(makePatient(2, 30, 5)); }));

    CHECK(patientIdOf(engine.popNext()) == 1);
    engine.enqueueWalkIn(makePatient(1, 30, 9));  // reusable once popped
    CHECK(engine.bufferSize() == 1);
    CHECK(engine.removePatient(2));
    engine.enqueueCritical(makePatient(2, 30, 9));  // reusable once removed
    CHECK(engine.heapSize() == 1);
}

// ---------------------------------------------------------------------------
// Test 7
// ---------------------------------------------------------------------------
void testCircularQueueStress() {
    CircularQueue<int> q(2);
    std::vector<int> model;  // reference FIFO (front = index 0)
    std::size_t capacity = q.capacity();
    int doublings = 0;
    int next_value = 0;

    const auto sameAsModel = [&] {
        std::vector<int> got;
        q.forEach([&got](int v) { got.push_back(v); });
        return got == model && q.size() == model.size();
    };
    const auto trackCapacity = [&] {
        if (q.capacity() != capacity) {
            CHECK(q.capacity() == capacity * 2);
            capacity = q.capacity();
            ++doublings;
        }
    };
    const auto pushOne = [&] {
        q.push(next_value);
        model.push_back(next_value++);
        trackCapacity();
    };
    const auto popOne = [&] {
        CHECK(q.front() == model.front());
        CHECK(q.pop() == model.front());
        model.erase(model.begin());
    };
    const auto eraseWhere = [&](int modulus) {
        const auto pred = [modulus](int v) { return v % modulus == 0; };
        const std::size_t before = model.size();
        model.erase(std::remove_if(model.begin(), model.end(), pred), model.end());
        CHECK(q.eraseIf(pred) == before - model.size());
    };

    // Phase A: push 3 / pop 2 keeps head chasing tail around the ring while
    // it slowly fills up and doubles many times.
    constexpr int kRounds = 1000;
    for (int round = 0; round < kRounds; ++round) {
        for (int i = 0; i < 3; ++i) pushOne();
        for (int i = 0; i < 2; ++i) popOne();
        if (round % 100 == 99) eraseWhere(3);
        if (round % 50 == 0) CHECK(sameAsModel());
    }
    CHECK(sameAsModel());
    CHECK(doublings >= 5);
    std::cout << "  capacity doublings in phase A: " << doublings << " (final capacity " << q.capacity() << ")\n";

    // Phase B: random mix, including pops on an empty queue.
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> op(0, 99);
    constexpr int kOps = 20000;
    for (int i = 0; i < kOps; ++i) {
        const int r = op(rng);
        if (r < 45) {
            pushOne();
        } else if (r < 90) {
            if (model.empty()) CHECK(throwsAs<std::out_of_range>([&] { q.pop(); }));
            else popOne();
        } else if (r < 92) {
            eraseWhere(5);
        } else if (!model.empty()) {
            CHECK(q.front() == model.front());
        }
        if (i % 100 == 0) CHECK(sameAsModel());
    }
    CHECK(sameAsModel());
    while (!model.empty()) popOne();
    CHECK(q.empty());
    q.push(1);
    q.clear();
    CHECK(q.empty());
    CHECK(throwsAs<std::out_of_range>([&] { (void)q.front(); }));
}

// ---------------------------------------------------------------------------
// Test 8: brute-force oracle (plain vector + sort)
// ---------------------------------------------------------------------------
class ReferenceTriage {
public:
    explicit ReferenceTriage(const TriageEngine::Config& cfg) : cfg_(cfg) {}

    void enqueue(Patient p, bool critical) {
        p.acuity_score = clamp(p.acuity_score);
        entries_.push_back({p, p.acuity_score, 0, !critical});
    }

    void age(int delta) {
        if (delta == 0) return;
        for (Entry& e : entries_) {
            if (!e.buffered) continue;
            e.wait += delta;
            maybePromote(e);
        }
    }

    bool update(int id, int score) {
        Entry* e = find(id);
        if (e == nullptr) return false;
        if (!e->buffered) {
            e->p.acuity_score = clamp(score);
        } else {
            e->base = clamp(score);
            maybePromote(*e);
        }
        return true;
    }

    bool remove(int id) {
        const auto it = std::find_if(entries_.begin(), entries_.end(),
                                     [id](const Entry& e) { return patientIdOf(e.p) == id; });
        if (it == entries_.end()) return false;
        entries_.erase(it);
        return true;
    }

    bool hasHeap() const { return heapCount() > 0; }

    Patient pop() {
        const Patient best = sortedHeap().front();
        remove(patientIdOf(best));
        return best;
    }

    std::vector<Patient> sortedHeap() const {
        std::vector<Patient> heap;
        for (const Entry& e : entries_) if (!e.buffered) heap.push_back(e.p);
        std::sort(heap.begin(), heap.end(), PatientPriorityCmp{});
        return heap;
    }

    std::vector<Patient> buffer() const {
        std::vector<Patient> fifo;
        for (const Entry& e : entries_) if (e.buffered) fifo.push_back(e.p);
        return fifo;
    }

    std::size_t heapCount() const {
        return static_cast<std::size_t>(std::count_if(entries_.begin(), entries_.end(),
                                                      [](const Entry& e) { return !e.buffered; }));
    }
    std::size_t bufferCount() const { return entries_.size() - heapCount(); }

    int randomLiveId(std::mt19937& rng) const {
        if (entries_.empty()) return -1;
        std::uniform_int_distribution<std::size_t> pick(0, entries_.size() - 1);
        return patientIdOf(entries_[pick(rng)].p);
    }

private:
    struct Entry {
        Patient p;
        int base;
        int wait;
        bool buffered;
    };

    static int clamp(long long s) {
        return static_cast<int>(std::clamp<long long>(s, TriageEngine::MIN_SCORE, TriageEngine::MAX_SCORE));
    }

    void maybePromote(Entry& e) const {
        const int live = clamp(e.base + static_cast<long long>(e.wait) * cfg_.aging_rate_per_minute);
        e.p.acuity_score = live;
        if (live >= cfg_.promotion_threshold || e.wait >= cfg_.starvation_ceiling) e.buffered = false;
    }

    Entry* find(int id) {
        for (Entry& e : entries_) if (patientIdOf(e.p) == id) return &e;
        return nullptr;
    }

    TriageEngine::Config cfg_;
    std::vector<Entry> entries_;  // insertion order == FIFO order for buffered ones
};

bool samePatient(const Patient& a, const Patient& b) {
    return patientIdOf(a) == patientIdOf(b) && a.acuity_score == b.acuity_score &&
           a.arrival_time == b.arrival_time;
}

bool sameSequence(const std::vector<Patient>& a, const std::vector<Patient>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) if (!samePatient(a[i], b[i])) return false;
    return true;
}

void testBruteForceOracle() {
    const TriageEngine::Config cfg = makeConfig(2, 75, 25, 4);
    TriageEngine engine(cfg);
    ReferenceTriage ref(cfg);

    std::mt19937 rng(2024);
    std::uniform_int_distribution<int> op(0, 99);
    std::uniform_int_distribution<int> score(-20, 130);  // exercises clamping
    std::uniform_int_distribution<int> arrival(0, 200);  // small range -> many ties
    std::uniform_int_distribution<int> delta(0, 10);

    constexpr int kOps = 5000;
    int next_id = 0;
    int pops = 0;
    int pop_mismatches = 0;
    int other_mismatches = 0;

    for (int i = 0; i < kOps; ++i) {
        const int r = op(rng);
        if (r < 45) {  // enqueue (occasionally a deliberate duplicate)
            const bool critical = r < 18;
            const bool duplicate = r % 9 == 0 && ref.heapCount() + ref.bufferCount() > 0;
            const int id = duplicate ? ref.randomLiveId(rng) : next_id++;
            const Patient p = makePatient(id, score(rng), arrival(rng));
            if (duplicate) {
                const bool threw = throwsAs<std::invalid_argument>([&] {
                    if (critical) engine.enqueueCritical(p);
                    else engine.enqueueWalkIn(p);
                });
                if (!threw) ++other_mismatches;
            } else {
                if (critical) engine.enqueueCritical(p);
                else engine.enqueueWalkIn(p);
                ref.enqueue(p, critical);
            }
        } else if (r < 60) {  // age
            const int d = delta(rng);
            engine.agePatients(d);
            ref.age(d);
        } else if (r < 82) {  // pop
            if (!ref.hasHeap()) {
                if (!throwsAs<std::out_of_range>([&] { engine.popNext(); })) ++pop_mismatches;
            } else {
                ++pops;
                if (!samePatient(engine.popNext(), ref.pop())) ++pop_mismatches;
            }
        } else if (r < 94) {  // update (sometimes an unknown id)
            std::uniform_int_distribution<int> pick(0, next_id + 5);
            const int id = pick(rng);
            const int s = score(rng);
            if (engine.updateScore(id, s) != ref.update(id, s)) ++other_mismatches;
        } else {  // remove (sometimes an unknown id)
            std::uniform_int_distribution<int> pick(0, next_id + 5);
            const int id = pick(rng);
            if (engine.removePatient(id) != ref.remove(id)) ++other_mismatches;
        }
        if (engine.heapSize() != ref.heapCount() || engine.bufferSize() != ref.bufferCount()) {
            ++other_mismatches;
        }
    }
    CHECK(sameSequence(engine.heapSnapshot(), ref.sortedHeap()));
    CHECK(sameSequence(engine.bufferSnapshot(), ref.buffer()));
    CHECK(pop_mismatches == 0);
    CHECK(other_mismatches == 0);
    std::cout << "  " << kOps << " ops, " << pops << " compared pops, mismatches: "
              << pop_mismatches + other_mismatches << '\n';
}

// ---------------------------------------------------------------------------
// Test 9
// ---------------------------------------------------------------------------
void testAgingIdempotency() {
    const TriageEngine::Config cfg = makeConfig(3, 100, 1000, 8);
    TriageEngine stepwise(cfg);
    TriageEngine once(cfg);
    stepwise.enqueueWalkIn(makePatient(1, 20, 0));
    once.enqueueWalkIn(makePatient(1, 20, 0));

    for (int i = 0; i < 10; ++i) stepwise.agePatients(1);
    once.agePatients(10);
    once.agePatients(0);  // must not change anything

    CHECK(stepwise.bufferSize() == 1);
    CHECK(once.bufferSize() == 1);
    const int a = stepwise.bufferSnapshot().at(0).acuity_score;
    const int b = once.bufferSnapshot().at(0).acuity_score;
    CHECK(a == b);
    CHECK(a == 50);  // 20 + 10 * 3
    std::cout << "  10 x 1 min -> " << a << ",  1 x 10 min -> " << b << '\n';
}

// ---------------------------------------------------------------------------
// Test 10 (information only)
// ---------------------------------------------------------------------------
void testBenchmark() {
    constexpr int kOps = 100000;
    std::mt19937 rng(99);
    std::uniform_int_distribution<int> score(1, 100);
    std::uniform_int_distribution<int> arrival(0, 1439);

    std::vector<Patient> patients;
    patients.reserve(kOps);
    for (int id = 0; id < kOps; ++id) patients.push_back(makePatient(id, score(rng), arrival(rng)));

    TriageEngine engine;
    const auto start = std::chrono::steady_clock::now();
    for (const Patient& p : patients) engine.enqueueCritical(p);
    std::size_t popped = 0;
    while (engine.hasReadyPatient()) {
        engine.popNext();
        ++popped;
    }
    const auto stop = std::chrono::steady_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(stop - start).count();
    std::cout << "  " << kOps << " enqueue + " << popped << " pop: " << ms << " ms\n";
}

}  // namespace

int main() {
    struct NamedTest {
        const char* name;
        void (*fn)();
    };
    const NamedTest tests[] = {
        {"Random order (50 patients, seed 42)", testRandomOrder},
        {"Tie-breaking", testTieBreaking},
        {"Starvation promotion", testStarvation},
        {"updateScore / removePatient", testUpdateAndRemove},
        {"Edge cases", testEdgeCases},
        {"Duplicate IDs", testDuplicateIds},
        {"CircularQueue stress", testCircularQueueStress},
        {"Brute-force oracle (5,000 ops)", testBruteForceOracle},
        {"Aging idempotency", testAgingIdempotency},
        {"Benchmark (information only)", testBenchmark},
    };

    int number = 1;
    for (const NamedTest& t : tests) {
        std::cout << "== Test " << number++ << ": " << t.name << " ==\n";
        try {
            t.fn();
        } catch (const std::exception& e) {
            ++g_failures;
            std::cerr << "  UNEXPECTED EXCEPTION: " << e.what() << '\n';
        }
    }

    assert(g_failures >= 0);
    if (g_failures == 0) {
        std::cout << "ALL TESTS PASSED\n";
        return 0;
    }
    std::cout << "FAILURES: " << g_failures << '\n';
    return 1;
}
