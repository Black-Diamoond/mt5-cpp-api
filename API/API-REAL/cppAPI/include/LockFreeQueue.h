#ifndef LOCKFREE_QUEUE_H
#define LOCKFREE_QUEUE_H

#include <atomic>
#include <vector>

// Lock-Free Single-Producer Single-Consumer Ring Buffer
// Ultra-fast for our use case (Reader Thread -> Sender Thread)
template<typename T>
class LockFreeQueue {
private:
    std::vector<T> buffer;
    std::atomic<size_t> head;
    std::atomic<size_t> tail;
    size_t capacity;

public:
    LockFreeQueue(size_t size) : capacity(size + 1), head(0), tail(0) {
        buffer.resize(capacity);
    }

    // Producer (Reader Thread)
    bool push(const T& item) {
        size_t current_tail = tail.load(std::memory_order_relaxed);
        size_t next_tail = (current_tail + 1) % capacity;
        
        if (next_tail == head.load(std::memory_order_acquire)) {
            return false; // Queue full
        }
        
        buffer[current_tail] = item;
        tail.store(next_tail, std::memory_order_release);
        return true;
    }

    // Consumer (Sender Thread)
    bool pop(T& item) {
        size_t current_head = head.load(std::memory_order_relaxed);
        
        if (current_head == tail.load(std::memory_order_acquire)) {
            return false; // Queue empty
        }
        
        item = buffer[current_head];
        head.store((current_head + 1) % capacity, std::memory_order_release);
        return true;
    }

    bool empty() const {
        return head.load(std::memory_order_acquire) == tail.load(std::memory_order_acquire);
    }
};

#endif
