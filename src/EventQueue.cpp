#include "EventQueue.hpp"
#include <utility>
#include <stdexcept>

EventQueue::EventQueue() = default;

bool EventQueue::hasHigherPriority(const Event& a, const Event& b) const {
    if (a.event_time != b.event_time) {
        return a.event_time < b.event_time;
    }
    return a.event_id < b.event_id;
}

void EventQueue::siftUp(size_t index) {
    while (index > 0 && hasHigherPriority(heap[index], heap[parent(index)])) {
        std::swap(heap[index], heap[parent(index)]);
        index = parent(index);
    }
}

void EventQueue::siftDown(size_t index) {
    size_t left = leftChild(index);
    size_t right = rightChild(index);
    size_t smallest = index;

    if (left < heap.size() && hasHigherPriority(heap[left], heap[smallest])) {
        smallest = left;
    }
    if (right < heap.size() && hasHigherPriority(heap[right], heap[smallest])) {
        smallest = right;
    }
    if (smallest != index) {
        std::swap(heap[index], heap[smallest]);
        siftDown(smallest);
    }
}

void EventQueue::push(const Event& event) {
    heap.push_back(event);
    siftUp(heap.size() - 1);
}

Event EventQueue::pop() {
    if (heap.empty()) {
        throw std::runtime_error("Attempt to pop from an empty EventQueue");
    }
    Event topEvent = heap.front();
    heap[0] = heap.back();
    heap.pop_back();
    if (!heap.empty()) {
        siftDown(0);
    }
    return topEvent;
}

const Event& EventQueue::top() const {
    if (heap.empty()) {
        throw std::runtime_error("Attempt to access top of an empty EventQueue");
    }
    return heap.front();
}

void EventQueue::clear() {
    heap.clear();
}

bool EventQueue::empty() const {
    return heap.empty();
}

size_t EventQueue::size() const {
    return heap.size();
}