// TriageEngine.cpp -- Member 1: Priority Intake & Triage Engine.
#include "TriageEngine.hpp"

#include <algorithm>
#include <climits>
#include <iomanip>

namespace {

constexpr int kNoWait = 0;
constexpr int kStatsPrecision = 2;

// Saturating add so very long simulations can never overflow `int`.
int saturatingAdd(int a, int b) noexcept {
    return (b > INT_MAX - a) ? INT_MAX : a + b;
}

void printPatientLine(std::ostream& os, const Patient& p) {
    os << "    id=" << std::setw(5) << patientIdOf(p)
       << "  acuity=" << std::setw(3) << p.acuity_score
       << "  arrival=" << std::setw(4) << p.arrival_time
       << "  name=" << p.name << '\n';
}

}  // namespace

// ---------------------------------------------------------------------------
// Construction / configuration
// ---------------------------------------------------------------------------
TriageEngine::TriageEngine() : TriageEngine(Config{}) {}

TriageEngine::TriageEngine(Config config)
    : config_(validated(config)), heap_(), buffer_(config_.fifo_capacity) {}

TriageEngine::Config TriageEngine::validated(Config config) {
    if (config.aging_rate_per_minute < 0) {
        throw std::invalid_argument("TriageEngine: aging_rate_per_minute must be >= 0");
    }
    if (config.starvation_ceiling < 1) {
        throw std::invalid_argument("TriageEngine: starvation_ceiling must be >= 1 minute");
    }
    if (config.fifo_capacity == 0) {
        throw std::invalid_argument("TriageEngine: fifo_capacity must be >= 1");
    }
    config.promotion_threshold = clampScore(config.promotion_threshold);
    return config;
}

int TriageEngine::clampScore(long long score) noexcept {
    return static_cast<int>(std::clamp<long long>(score, MIN_SCORE, MAX_SCORE));
}

// ---------------------------------------------------------------------------
// Membership helpers
// ---------------------------------------------------------------------------
bool TriageEngine::inHeap(int patient_id) const {
    return heap_.observer().position.count(patient_id) != 0;
}

bool TriageEngine::inBuffer(int patient_id) const {
    return buffer_ids_.count(patient_id) != 0;
}

void TriageEngine::ensureNewId(int patient_id) const {
    if (inHeap(patient_id) || inBuffer(patient_id)) {
        throw std::invalid_argument("TriageEngine: duplicate patient_id " + std::to_string(patient_id));
    }
}

// ---------------------------------------------------------------------------
// Intake
// ---------------------------------------------------------------------------
void TriageEngine::enqueueCritical(Patient patient) {
    ensureNewId(patientIdOf(patient));
    patient.acuity_score = clampScore(patient.acuity_score);
    pushToHeap(std::move(patient));
    ++stats_.total_enqueued;
    ++stats_.total_critical;
}

void TriageEngine::enqueueWalkIn(Patient patient) {
    ensureNewId(patientIdOf(patient));
    patient.acuity_score = clampScore(patient.acuity_score);
    const int base = patient.acuity_score;
    pushToBuffer(BufferedPatient{std::move(patient), base, kNoWait});
    ++stats_.total_enqueued;
    ++stats_.total_walkin;
}

void TriageEngine::pushToHeap(Patient patient) {
    heap_.push(std::move(patient));
    stats_.max_heap_size = std::max(stats_.max_heap_size, heap_.size());
}

void TriageEngine::pushToBuffer(BufferedPatient bp) {
    buffer_ids_.insert(patientIdOf(bp.patient));
    buffer_.push(std::move(bp));
    stats_.max_buffer_size = std::max(stats_.max_buffer_size, buffer_.size());
}

// ---------------------------------------------------------------------------
// Aging & promotion
// ---------------------------------------------------------------------------
int TriageEngine::liveScoreOf(const BufferedPatient& bp) const noexcept {
    // Always derived from base_score, so aging is idempotent: ten 1-minute
    // ticks give exactly the same result as one 10-minute tick.
    const long long gained = static_cast<long long>(bp.wait_minutes) * config_.aging_rate_per_minute;
    return clampScore(bp.base_score + gained);
}

void TriageEngine::refreshLiveScore(BufferedPatient& bp) const noexcept {
    bp.patient.acuity_score = liveScoreOf(bp);
}

TriageEngine::PromotionReason TriageEngine::promotionReasonOf(const BufferedPatient& bp) const noexcept {
    if (liveScoreOf(bp) >= config_.promotion_threshold) return PromotionReason::Score;
    if (bp.wait_minutes >= config_.starvation_ceiling) return PromotionReason::Starvation;
    return PromotionReason::None;
}

void TriageEngine::agePatients(int delta_minutes) {
    if (delta_minutes < 0) {
        throw std::invalid_argument("TriageEngine::agePatients: delta_minutes must be >= 0");
    }
    if (delta_minutes == 0) return;

    // Rotate the ring exactly once: every patient is popped, aged, and either
    // promoted or pushed back.  Survivors keep their relative FIFO order.
    const std::size_t waiting = buffer_.size();
    for (std::size_t k = 0; k < waiting; ++k) {
        BufferedPatient bp = buffer_.pop();
        bp.wait_minutes = saturatingAdd(bp.wait_minutes, delta_minutes);
        refreshLiveScore(bp);
        const PromotionReason reason = promotionReasonOf(bp);
        if (reason == PromotionReason::None) {
            buffer_.push(std::move(bp));
        } else {
            buffer_ids_.erase(patientIdOf(bp.patient));
            promote(std::move(bp), reason);
        }
    }
}

// Fairness note: patients do NOT age once they are inside the heap.
// Aging heap entries would change every key on every tick, forcing an O(n)
// re-heapify per tick and making the composite key unstable while patients
// sit in the heap.  Keeping heap keys frozen keeps push/pop at O(log n) and
// the ordering deterministic; starvation is prevented in the FIFO lane
// (the starvation ceiling), and Member 4 can still boost a long-waiting heap
// patient explicitly through updateScore() in O(log n).
void TriageEngine::promote(BufferedPatient bp, PromotionReason reason) {
    refreshLiveScore(bp);  // the heap key is the live score at promotion time
    recordPromotion(bp.wait_minutes, reason);
    pushToHeap(std::move(bp.patient));
}

void TriageEngine::recordPromotion(int wait_minutes, PromotionReason reason) {
    switch (reason) {
        case PromotionReason::Score:      ++stats_.total_promoted_by_score; break;
        case PromotionReason::Starvation: ++stats_.total_promoted_by_starvation; break;
        case PromotionReason::Flush:      ++stats_.total_promoted_by_flush; break;
        case PromotionReason::None:       break;
    }
    ++promoted_count_;
    promoted_wait_sum_ += wait_minutes;
    stats_.max_promoted_wait_minutes = std::max(stats_.max_promoted_wait_minutes, wait_minutes);
    stats_.avg_promoted_wait_minutes =
        static_cast<double>(promoted_wait_sum_) / static_cast<double>(promoted_count_);
}

void TriageEngine::flushBuffer() {
    while (!buffer_.empty()) {
        BufferedPatient bp = buffer_.pop();
        buffer_ids_.erase(patientIdOf(bp.patient));
        promote(std::move(bp), PromotionReason::Flush);
    }
}

// ---------------------------------------------------------------------------
// Doctor side
// ---------------------------------------------------------------------------
Patient TriageEngine::popNext() {
    if (heap_.empty()) throw std::out_of_range("TriageEngine::popNext: no patient in the heap");
    Patient next = heap_.pop();
    ++stats_.total_popped;
    return next;
}

const Patient& TriageEngine::peekNext() const {
    if (heap_.empty()) throw std::out_of_range("TriageEngine::peekNext: no patient in the heap");
    return heap_.peek();
}

bool TriageEngine::empty() const noexcept { return heap_.empty() && buffer_.empty(); }
bool TriageEngine::hasReadyPatient() const noexcept { return !heap_.empty(); }
std::size_t TriageEngine::heapSize() const noexcept { return heap_.size(); }
std::size_t TriageEngine::bufferSize() const noexcept { return buffer_.size(); }
std::size_t TriageEngine::totalPatients() const noexcept { return heap_.size() + buffer_.size(); }
const TriageEngine::Config& TriageEngine::config() const noexcept { return config_; }
const TriageEngine::Stats& TriageEngine::stats() const noexcept { return stats_; }

// ---------------------------------------------------------------------------
// Live edits
// ---------------------------------------------------------------------------
bool TriageEngine::updateScore(int patient_id, int new_score) {
    const int score = clampScore(new_score);
    const auto& positions = heap_.observer().position;
    const auto it = positions.find(patient_id);
    if (it != positions.end()) {
        heap_.updateAt(it->second, [score](Patient& p) { p.acuity_score = score; });
        return true;
    }
    return updateInBuffer(patient_id, score);
}

bool TriageEngine::updateInBuffer(int patient_id, int new_score) {
    if (!inBuffer(patient_id)) return false;
    const auto sameId = [patient_id](const BufferedPatient& bp) { return patientIdOf(bp.patient) == patient_id; };
    BufferedPatient* bp = buffer_.findIf(sameId);
    if (bp == nullptr) return false;  // defensive: id set and ring disagree

    bp->base_score = new_score;
    refreshLiveScore(*bp);
    const PromotionReason reason = promotionReasonOf(*bp);
    if (reason != PromotionReason::None) {
        BufferedPatient promoted = std::move(*bp);
        buffer_.eraseIf(sameId);  // `bp` must not be used after this line
        buffer_ids_.erase(patient_id);
        promote(std::move(promoted), reason);
    }
    return true;
}

bool TriageEngine::removePatient(int patient_id) {
    const auto& positions = heap_.observer().position;
    const auto it = positions.find(patient_id);
    if (it != positions.end()) {
        heap_.eraseAt(it->second);
        ++stats_.total_removed;
        return true;
    }
    return removeFromBuffer(patient_id);
}

bool TriageEngine::removeFromBuffer(int patient_id) {
    if (!inBuffer(patient_id)) return false;
    const auto sameId = [patient_id](const BufferedPatient& bp) { return patientIdOf(bp.patient) == patient_id; };
    if (buffer_.eraseIf(sameId) == 0) return false;
    buffer_ids_.erase(patient_id);
    ++stats_.total_removed;
    return true;
}

void TriageEngine::clear() {
    heap_.clear();
    buffer_.clear();
    buffer_ids_.clear();
}

// ---------------------------------------------------------------------------
// Inspection
// ---------------------------------------------------------------------------
std::vector<Patient> TriageEngine::heapSnapshot() const {
    std::vector<Patient> sorted = heap_.data();
    std::sort(sorted.begin(), sorted.end(), PatientPriorityCmp{});
    return sorted;
}

std::vector<Patient> TriageEngine::bufferSnapshot() const {
    std::vector<Patient> fifo;
    fifo.reserve(buffer_.size());
    buffer_.forEach([&fifo](const BufferedPatient& bp) { fifo.push_back(bp.patient); });
    return fifo;
}

void TriageEngine::dump(std::ostream& os) const {
    const std::ios_base::fmtflags old_flags = os.flags();
    const std::streamsize old_precision = os.precision();

    os << "---- TriageEngine dump ----\n";
    os << "  Heap (" << heap_.size() << " patients, highest priority first):\n";
    for (const Patient& p : heapSnapshot()) printPatientLine(os, p);
    os << "  FIFO buffer (" << buffer_.size() << " patients, oldest first):\n";
    buffer_.forEach([&os](const BufferedPatient& bp) {
        printPatientLine(os, bp.patient);
        os << "      base=" << bp.base_score << "  waited=" << bp.wait_minutes << " min\n";
    });

    const Stats& s = stats_;
    os << "  Stats:\n"
       << "    enqueued=" << s.total_enqueued << " (critical=" << s.total_critical
       << ", walk-in=" << s.total_walkin << ")\n"
       << "    promoted: by score=" << s.total_promoted_by_score
       << ", by starvation=" << s.total_promoted_by_starvation
       << ", by flush=" << s.total_promoted_by_flush << '\n'
       << "    popped=" << s.total_popped << "  removed=" << s.total_removed << '\n'
       << "    max heap size=" << s.max_heap_size << "  max buffer size=" << s.max_buffer_size << '\n'
       << "    promoted wait: avg=" << std::fixed << std::setprecision(kStatsPrecision)
       << s.avg_promoted_wait_minutes << " min, max=" << s.max_promoted_wait_minutes << " min\n";
    os << "---------------------------\n";

    os.flags(old_flags);
    os.precision(old_precision);
}
