// Measures throughput of the SPSC queue with one producer and one consumer.
#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>

#include "spsc_queue.hpp"

int main() {
    constexpr std::uint64_t kItems = 20000000;  // 20 million
    constexpr std::size_t kCapacity = 4096;

    spsc::Queue<std::uint64_t> q(kCapacity);
    std::atomic<bool> done{false};
    std::uint64_t consumed = 0;

    const auto start = std::chrono::steady_clock::now();

    std::thread producer([&] {
        for (std::uint64_t i = 0; i < kItems; ++i) {
            while (!q.push(i)) {
                std::this_thread::yield();
            }
        }
        done.store(true, std::memory_order_release);
    });

    std::thread consumer([&] {
        std::uint64_t value = 0;
        while (true) {
            if (q.pop(value)) {
                ++consumed;
                continue;
            }
            if (done.load(std::memory_order_acquire) && q.empty()) {
                break;
            }
            std::this_thread::yield();
        }
    });

    producer.join();
    consumer.join();

    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const double per_second = static_cast<double>(consumed) / elapsed;

    std::cout << "capacity:    " << kCapacity << " slots\n";
    std::cout << "items:       " << consumed << "\n";
    std::cout << "elapsed:     " << elapsed << " s\n";
    std::cout << "throughput:  " << per_second / 1e6 << " million items/s\n";
    std::cout << "per item:    " << (elapsed / static_cast<double>(consumed)) * 1e9 << " ns\n";
    return consumed == kItems ? 0 : 1;
}
