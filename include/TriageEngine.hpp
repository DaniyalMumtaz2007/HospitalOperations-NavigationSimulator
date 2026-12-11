// TriageEngine.hpp -- Member 1: Priority Intake & Triage Engine.
//
// Two-lane intake for the hospital simulator:
//   * Critical patients go straight into a binary max-heap.
//   * Walk-ins wait in a FIFO ring buffer, "age" while they wait, and are
//     promoted into the heap once their live score reaches the promotion
//     threshold or they have waited past the starvation ceiling.
// The caller decides which lane a patient uses; no critical cutoff is
// hardcoded here.  Headless, STL only.
#pragma once

#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Types.hpp"

// ---------------------------------------------------------------------------
// Adapter for the shared Patient contract.  The spec calls the identifier
// `patient_id`; the real Types.hpp names it `id`.  Every access goes through
// this single function, so a future rename only has to change one line.
// ---------------------------------------------------------------------------
[[nodiscard]] inline int patientIdOf(const Patient& p) noexcept { return p.id; }

// ---------------------------------------------------------------------------
// Composite ordering: higher acuity wins, then earlier arrival, then lower id.
// operator()(a, b) == true means `a` has HIGHER priority than `b`.
// ---------------------------------------------------------------------------
struct PatientPriorityCmp {
    // O(1)
    [[nodiscard]] bool operator()(const Patient& a, const Patient& b) const noexcept {
        if (a.acuity_score != b.acuity_score) return a.acuity_score > b.acuity_score;
        if (a.arrival_time != b.arrival_time) return a.arrival_time < b.arrival_time;
        return patientIdOf(a) < patientIdOf(b);
    }
};

// ---------------------------------------------------------------------------
// Position-tracking hook for MaxHeap.  An observer is told every time an
// element lands on a slot (`placed`) or leaves the heap (`removed`).
// The default observer does nothing and is optimised away completely.
// ---------------------------------------------------------------------------
template <typename T>
struct NullHeapObserver {
    void placed(const T& /*value*/, std::size_t /*index*/) noexcept {}
    void removed(const T& /*value*/) noexcept {}
};

// ---------------------------------------------------------------------------
// MaxHeap<T, Compare, Observer>: generic binary max-heap on a std::vector.
// Compare(a, b) == true means `a` has HIGHER priority (sits closer to root).
// ---------------------------------------------------------------------------
template <typename T, typename Compare, typename Observer = NullHeapObserver<T>>
class MaxHeap {
public:
    explicit MaxHeap(Compare cmp = Compare{}, Observer observer = Observer{})
        : cmp_(std::move(cmp)), observer_(std::move(observer)) {}

    // O(log n)
    void push(T value) {
        data_.push_back(std::move(value));
        const std::size_t last = data_.size() - 1;
        observer_.placed(data_[last], last);
        siftUp(last);
    }

    // O(log n). Throws std::out_of_range when empty.
    T pop() { return eraseAt(rootIndex("MaxHeap::pop")); }

    // O(1). Throws std::out_of_range when empty.
    [[nodiscard]] const T& peek() const { return data_[rootIndex("MaxHeap::peek")]; }

    // O(1)
    [[nodiscard]] std::size_t size() const noexcept { return data_.size(); }
    // O(1)
    [[nodiscard]] bool empty() const noexcept { return data_.empty(); }
    // O(1) read-only view of the raw heap array (heap order, not sorted).
    [[nodiscard]] const std::vector<T>& data() const noexcept { return data_; }
    // O(1) read-only access to the position-tracking observer.
    [[nodiscard]] const Observer& observer() const noexcept { return observer_; }

    // O(n): every element is reported to the observer as removed.
    void clear() {
        for (const T& value : data_) observer_.removed(value);
        data_.clear();
    }

    // O(log n). Applies `mutator` to the element at `index`, then re-balances.
    // The mutator may change the priority key but must not change the
    // identity the observer tracks.  Throws std::out_of_range on bad index.
    template <typename Mutator>
    void updateAt(std::size_t index, Mutator&& mutator) {
        checkIndex(index, "MaxHeap::updateAt");
        mutator(data_[index]);
        rebalance(index);
    }

    // O(log n). Removes and returns the element at `index`.
    // Throws std::out_of_range on bad index.
    T eraseAt(std::size_t index) {
        checkIndex(index, "MaxHeap::eraseAt");
        T removed = std::move(data_[index]);
        observer_.removed(removed);
        const std::size_t last = data_.size() - 1;
        if (index != last) {
            data_[index] = std::move(data_[last]);
            data_.pop_back();
            observer_.placed(data_[index], index);
            rebalance(index);
        } else {
            data_.pop_back();
        }
        return removed;
    }

    // O(n) search + O(log n) fix-up. Updates the first match; false if none.
    template <typename Pred, typename Mutator>
    bool updateIf(Pred&& pred, Mutator&& mutator) {
        const std::size_t index = findIndex(pred);
        if (index == npos) return false;
        updateAt(index, std::forward<Mutator>(mutator));
        return true;
    }

    // O(n) search + O(log n) fix-up. Erases the first match; false if none.
    template <typename Pred>
    bool eraseIf(Pred&& pred) {
        const std::size_t index = findIndex(pred);
        if (index == npos) return false;
        eraseAt(index);
        return true;
    }

private:
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

    [[nodiscard]] static std::size_t parentOf(std::size_t i) noexcept { return (i - 1) / 2; }
    [[nodiscard]] static std::size_t leftOf(std::size_t i) noexcept { return 2 * i + 1; }

    std::size_t rootIndex(const char* who) const {
        if (data_.empty()) throw std::out_of_range(std::string(who) + ": heap is empty");
        return 0;
    }

    void checkIndex(std::size_t index, const char* who) const {
        if (index >= data_.size()) throw std::out_of_range(std::string(who) + ": index out of range");
    }

    template <typename Pred>
    std::size_t findIndex(Pred& pred) const {
        for (std::size_t i = 0; i < data_.size(); ++i) {
            if (pred(data_[i])) return i;
        }
        return npos;
    }

    void swapSlots(std::size_t a, std::size_t b) {
        std::swap(data_[a], data_[b]);
        observer_.placed(data_[a], a);
        observer_.placed(data_[b], b);
    }

    // Returns the final index of the element.
    std::size_t siftUp(std::size_t i) {
        while (i > 0 && cmp_(data_[i], data_[parentOf(i)])) {
            swapSlots(i, parentOf(i));
            i = parentOf(i);
        }
        return i;
    }

    void siftDown(std::size_t i) {
        const std::size_t n = data_.size();
        for (;;) {
            const std::size_t left = leftOf(i);
            const std::size_t right = left + 1;
            std::size_t best = i;
            if (left < n && cmp_(data_[left], data_[best])) best = left;
            if (right < n && cmp_(data_[right], data_[best])) best = right;
            if (best == i) return;
            swapSlots(i, best);
            i = best;
        }
    }

    void rebalance(std::size_t i) {
        if (siftUp(i) == i) siftDown(i);
    }

    std::vector<T> data_;
    Compare cmp_;
    Observer observer_;
};

// ---------------------------------------------------------------------------
// CircularQueue<T>: FIFO ring buffer (head, tail, count) that doubles its
// capacity when full.  T must be default-constructible and movable.
// ---------------------------------------------------------------------------
template <typename T>
class CircularQueue {
public:
    static constexpr std::size_t kDefaultCapacity = 16;
    static constexpr std::size_t kGrowthFactor = 2;

    // O(capacity). A requested capacity of 0 is bumped to 1.
    explicit CircularQueue(std::size_t initial_capacity = kDefaultCapacity)
        : buffer_(initial_capacity == 0 ? 1 : initial_capacity) {}

    // Amortised O(1); O(n) on the push that triggers a doubling.
    void push(T value) {
        if (count_ == buffer_.size()) grow();
        buffer_[tail_] = std::move(value);
        tail_ = advance(tail_);
        ++count_;
    }

    // O(1). Throws std::out_of_range when empty.
    T pop() {
        requireNonEmpty("CircularQueue::pop");
        T value = std::move(buffer_[head_]);
        buffer_[head_] = T{};  // release resources held by the vacated slot
        head_ = advance(head_);
        --count_;
        return value;
    }

    // O(1). Throws std::out_of_range when empty.
    [[nodiscard]] const T& front() const {
        requireNonEmpty("CircularQueue::front");
        return buffer_[head_];
    }

    // O(1)
    [[nodiscard]] std::size_t size() const noexcept { return count_; }
    // O(1)
    [[nodiscard]] bool empty() const noexcept { return count_ == 0; }
    // O(1)
    [[nodiscard]] std::size_t capacity() const noexcept { return buffer_.size(); }

    // O(capacity). Keeps the current capacity.
    void clear() {
        for (T& slot : buffer_) slot = T{};
        head_ = tail_ = count_ = 0;
    }

    // O(n). Visits elements oldest-first, read-only.
    template <typename Fn>
    void forEach(Fn&& fn) const {
        for (std::size_t k = 0; k < count_; ++k) fn(buffer_[physical(k)]);
    }

    // O(n). Pointer to the first (oldest) element matching pred, or nullptr.
    template <typename Pred>
    [[nodiscard]] T* findIf(Pred&& pred) {
        for (std::size_t k = 0; k < count_; ++k) {
            T& slot = buffer_[physical(k)];
            if (pred(slot)) return &slot;
        }
        return nullptr;
    }

    // O(n). Removes every element matching pred, keeping FIFO order of the
    // survivors. Returns the number of removed elements.
    template <typename Pred>
    std::size_t eraseIf(Pred&& pred) {
        std::size_t kept = 0;
        for (std::size_t k = 0; k < count_; ++k) {
            T& slot = buffer_[physical(k)];
            if (pred(slot)) continue;
            if (kept != k) buffer_[physical(kept)] = std::move(slot);
            ++kept;
        }
        for (std::size_t k = kept; k < count_; ++k) buffer_[physical(k)] = T{};
        const std::size_t removed = count_ - kept;
        count_ = kept;
        tail_ = physical(kept);
        return removed;
    }

private:
    [[nodiscard]] std::size_t advance(std::size_t i) const noexcept { return (i + 1) % buffer_.size(); }
    // Logical position k (0 = oldest) -> physical slot.
    [[nodiscard]] std::size_t physical(std::size_t k) const noexcept { return (head_ + k) % buffer_.size(); }

    void requireNonEmpty(const char* who) const {
        if (count_ == 0) throw std::out_of_range(std::string(who) + ": queue is empty");
    }

    // Unrolls the ring into a bigger array so the oldest element is at 0.
    void grow() {
        std::vector<T> bigger(buffer_.size() * kGrowthFactor);
        for (std::size_t k = 0; k < count_; ++k) bigger[k] = std::move(buffer_[physical(k)]);
        buffer_.swap(bigger);
        head_ = 0;
        tail_ = count_;
    }

    std::vector<T> buffer_;
    std::size_t head_ = 0;   // index of the oldest element
    std::size_t tail_ = 0;   // index where the next push goes
    std::size_t count_ = 0;  // number of stored elements
};

// ---------------------------------------------------------------------------
// TriageEngine
// ---------------------------------------------------------------------------
class TriageEngine {
public:
    static constexpr int MIN_SCORE = 1;
    static constexpr int MAX_SCORE = 100;

    struct Config {
        int aging_rate_per_minute = 1;   // score points gained per waited minute
        int promotion_threshold = 50;    // live score that triggers promotion
        int starvation_ceiling = 60;     // minutes in FIFO before forced promotion
        std::size_t fifo_capacity = 128; // initial ring-buffer capacity
    };

    struct Stats {
        std::size_t total_enqueued = 0;
        std::size_t total_critical = 0;
        std::size_t total_walkin = 0;
        std::size_t total_promoted_by_score = 0;
        std::size_t total_promoted_by_starvation = 0;
        std::size_t total_promoted_by_flush = 0;  // extra: forced by flushBuffer()
        std::size_t total_popped = 0;
        std::size_t total_removed = 0;
        std::size_t max_heap_size = 0;
        std::size_t max_buffer_size = 0;
        double avg_promoted_wait_minutes = 0.0;  // over every walk-in moved to the heap
        int max_promoted_wait_minutes = 0;
    };

    // O(capacity). Uses the default Config.
    TriageEngine();
    // O(capacity). Throws std::invalid_argument on an invalid Config.
    explicit TriageEngine(Config config);

    // Duplicate protection: a patient_id may live in exactly one place
    // (heap OR buffer) at a time.  Enqueueing an id that is already inside
    // the engine throws std::invalid_argument and leaves the engine unchanged.
    // Once a patient is popped or removed, the id may be reused.

    // O(log n). Clamps acuity into [1,100] and pushes straight into the heap.
    void enqueueCritical(Patient patient);
    // Amortised O(1). Clamps acuity into [1,100] and appends to the FIFO.
    // Promotion is evaluated on the next agePatients()/updateScore() call.
    void enqueueWalkIn(Patient patient);

    // O(m log n) with m = buffered patients. Ages the FIFO and promotes.
    // 0 is a no-op; a negative delta throws std::invalid_argument.
    void agePatients(int delta_minutes);

    // O(log n). Removes the most urgent heap patient. Throws std::out_of_range if heap empty.
    Patient popNext();
    // O(1). Most urgent heap patient. Throws std::out_of_range if heap empty.
    [[nodiscard]] const Patient& peekNext() const;

    // O(1). True when neither the heap nor the buffer holds a patient.
    [[nodiscard]] bool empty() const noexcept;
    // O(1). True when popNext() would succeed (heap is non-empty).
    [[nodiscard]] bool hasReadyPatient() const noexcept;
    // O(1)
    [[nodiscard]] std::size_t heapSize() const noexcept;
    // O(1)
    [[nodiscard]] std::size_t bufferSize() const noexcept;
    // O(1)
    [[nodiscard]] std::size_t totalPatients() const noexcept;

    // Heap: O(log n) via the index map. FIFO: O(m + log n).
    // Clamps new_score. A buffered patient that now qualifies is promoted at once.
    bool updateScore(int patient_id, int new_score);
    // Heap: O(log n) via the index map. FIFO: O(m). True only if found.
    bool removePatient(int patient_id);

    // O(m log n). Moves every buffered patient into the heap (FIFO order).
    void flushBuffer();
    // O(n + m + capacity). Empties both structures; lifetime Stats are kept.
    void clear();

    // O(1)
    [[nodiscard]] const Config& config() const noexcept;
    // O(1). Avg/max promoted wait are kept up to date incrementally.
    [[nodiscard]] const Stats& stats() const noexcept;

    // O(n log n). Copy of the heap sorted highest priority first.
    [[nodiscard]] std::vector<Patient> heapSnapshot() const;
    // O(m). Copy of the buffer in FIFO order, acuity_score = live score.
    [[nodiscard]] std::vector<Patient> bufferSnapshot() const;
    // O(n log n + m). Prints heap, buffer and stats.
    void dump(std::ostream& os = std::cout) const;

private:
    // A walk-in waiting in the FIFO.  live score = clamp(base + wait*rate).
    struct BufferedPatient {
        Patient patient{};
        int base_score = MIN_SCORE;
        int wait_minutes = 0;
    };

    enum class PromotionReason { None, Score, Starvation, Flush };

    // Heap observer: owns the id -> heap index map, giving O(1) lookups.
    // Living inside the heap keeps the engine safely copyable/movable.
    struct PatientIndexTracker {
        std::unordered_map<int, std::size_t> position;
        void placed(const Patient& p, std::size_t index) { position[patientIdOf(p)] = index; }
        void removed(const Patient& p) { position.erase(patientIdOf(p)); }
    };

    using PatientHeap = MaxHeap<Patient, PatientPriorityCmp, PatientIndexTracker>;

    static Config validated(Config config);
    [[nodiscard]] static int clampScore(long long score) noexcept;

    void ensureNewId(int patient_id) const;
    [[nodiscard]] bool inHeap(int patient_id) const;
    [[nodiscard]] bool inBuffer(int patient_id) const;

    [[nodiscard]] int liveScoreOf(const BufferedPatient& bp) const noexcept;
    void refreshLiveScore(BufferedPatient& bp) const noexcept;
    [[nodiscard]] PromotionReason promotionReasonOf(const BufferedPatient& bp) const noexcept;

    void pushToHeap(Patient patient);
    void pushToBuffer(BufferedPatient bp);
    void promote(BufferedPatient bp, PromotionReason reason);
    void recordPromotion(int wait_minutes, PromotionReason reason);

    bool updateInBuffer(int patient_id, int new_score);
    bool removeFromBuffer(int patient_id);

    Config config_;
    PatientHeap heap_;
    CircularQueue<BufferedPatient> buffer_;
    std::unordered_set<int> buffer_ids_;  // O(1) membership for the FIFO lane
    Stats stats_;
    long long promoted_wait_sum_ = 0;
    std::size_t promoted_count_ = 0;
};
