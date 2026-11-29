#ifndef EVENT_QUEUE_HPP
#define EVENT_QUEUE_HPP

#include "Types.hpp"
#include <vector>
#include <cstddef>
#include <stdexcept>

class EventQueue {
private:
    std::vector<Event> heap;

    size_t parent(size_t i) const { return (i - 1) / 2; }
    size_t leftChild(size_t i) const { return (2 * i) + 1; }
    size_t rightChild(size_t i) const { return (2 * i) + 2; }

    void siftUp(size_t index);
    void siftDown(size_t index);
    bool hasHigherPriority(const Event& a, const Event& b) const;

public:
    EventQueue();
    ~EventQueue() = default;

    EventQueue(const EventQueue&) = default;
    EventQueue& operator=(const EventQueue&) = default;

    void push(const Event& event);
    Event pop();
    const Event& top() const;

    bool empty() const;
    size_t size() const;
    void clear();
};

#endif // EVENT_QUEUE_HPP