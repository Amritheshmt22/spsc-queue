// A lock-free single-producer / single-consumer ring buffer.
//
// The constraint is the design: exactly one thread may call push() and
// exactly one may call pop(). That restriction is what lets the queue work
// without a mutex - each index is written by only one thread, so there is no
// contention, only the need to publish it in the right order.
//
//   head_  written only by the consumer, read by the producer
//   tail_  written only by the producer, read by the consumer
//
// Both live on their own cache line (alignas(64)) so the two threads are not
// fighting over the same line of cache. That padding is worth more than any
// cleverness in the algorithm.
#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <utility>

namespace spsc {

template <typename T>
class Queue {
public:
    // Rounds the capacity up to a power of two so the index wrap is a mask
    // instead of a modulo (which is a division, and slow).
    explicit Queue(std::size_t capacity) {
        std::size_t size = 1;
        while (size < capacity) {
            size <<= 1;
        }
        mask_ = size - 1;
        buffer_ = std::make_unique<T[]>(size);
    }

    Queue(const Queue&) = delete;
    Queue& operator=(const Queue&) = delete;

    // Producer side. Returns false when the queue is full.
    bool push(const T& value) {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        // The head is only written by the consumer, so an acquire load is
        // enough to see its latest value before we decide there is room.
        const std::size_t head = head_.load(std::memory_order_acquire);
        if (tail - head > mask_) {
            return false;  // size == capacity
        }
        buffer_[tail & mask_] = value;
        // Release: the value must be visible before the index that exposes it.
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    bool push(T&& value) {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t head = head_.load(std::memory_order_acquire);
        if (tail - head > mask_) {
            return false;
        }
        buffer_[tail & mask_] = std::move(value);
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    // Consumer side. Returns false when the queue is empty.
    bool pop(T& out) {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        if (head == tail) {
            return false;
        }
        out = std::move(buffer_[head & mask_]);
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // Approximate: the other side may change the answer immediately.
    std::size_t size() const {
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        const std::size_t head = head_.load(std::memory_order_acquire);
        return tail - head;
    }

    bool empty() const { return size() == 0; }

    std::size_t capacity() const { return mask_ + 1; }

private:
    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
    std::size_t mask_;
    std::unique_ptr<T[]> buffer_;
};

}  // namespace spsc
