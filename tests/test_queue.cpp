// Tests for the SPSC queue. No framework: a CHECK macro that records failures
// and a main() that reports them, which keeps the build to one command.
#include <atomic>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "spsc_queue.hpp"

static int failures = 0;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  "    \
                      << #cond << "\n";                                    \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

void test_fifo_order() {
    spsc::Queue<int> q(4);
    for (int i = 1; i <= 4; ++i) {
        CHECK(q.push(i));
    }
    int value = 0;
    for (int i = 1; i <= 4; ++i) {
        CHECK(q.pop(value));
        CHECK(value == i);
    }
    CHECK(q.empty());
}

void test_capacity_limit() {
    spsc::Queue<int> q(4);
    CHECK(q.capacity() == 4);
    for (int i = 0; i < 4; ++i) {
        CHECK(q.push(i));
    }
    CHECK(!q.push(99));   // full
    CHECK(q.size() == 4);
    int value = 0;
    CHECK(q.pop(value));
    CHECK(q.push(99));    // room again after one pop
}

void test_wraparound() {
    spsc::Queue<int> q(4);
    int value = 0;
    // Push and pop repeatedly so the indices wrap past the buffer end twice.
    for (int round = 0; round < 10; ++round) {
        for (int i = 0; i < 3; ++i) {
            CHECK(q.push(round * 10 + i));
        }
        for (int i = 0; i < 3; ++i) {
            CHECK(q.pop(value));
            CHECK(value == round * 10 + i);
        }
    }
    CHECK(q.empty());
}

void test_empty_pop_fails() {
    spsc::Queue<int> q(2);
    int value = 0;
    CHECK(!q.pop(value));
    CHECK(q.empty());
    CHECK(q.size() == 0);
}

void test_non_power_of_two_capacity_rounds_up() {
    spsc::Queue<int> q(5);
    CHECK(q.capacity() == 8);
    for (int i = 0; i < 8; ++i) {
        CHECK(q.push(i));
    }
    CHECK(!q.push(8));
}

void test_moves_strings() {
    spsc::Queue<std::string> q(4);
    std::string big(1024, 'x');
    CHECK(q.push(std::move(big)));
    CHECK(q.push(std::string("small")));
    std::string out;
    CHECK(q.pop(out));
    CHECK(out.size() == 1024);
    CHECK(q.pop(out));
    CHECK(out == "small");
}

void test_multithreaded_ordering_and_count() {
    constexpr std::size_t kItems = 1000000;
    spsc::Queue<std::uint64_t> q(1024);

    std::atomic<bool> producer_done{false};
    std::uint64_t produced_sum = 0;
    std::uint64_t consumed_sum = 0;
    std::size_t consumed = 0;
    bool order_ok = true;

    std::thread producer([&] {
        for (std::uint64_t i = 1; i <= kItems; ++i) {
            while (!q.push(i)) {
                std::this_thread::yield();  // full: let the consumer run
            }
            produced_sum += i;
        }
        producer_done.store(true, std::memory_order_release);
    });

    std::thread consumer([&] {
        std::uint64_t expected = 1;
        std::uint64_t value = 0;
        while (true) {
            if (q.pop(value)) {
                if (value != expected) {
                    order_ok = false;
                }
                ++expected;
                consumed_sum += value;
                ++consumed;
                continue;
            }
            if (producer_done.load(std::memory_order_acquire) && q.empty()) {
                break;
            }
            std::this_thread::yield();
        }
    });

    producer.join();
    consumer.join();

    CHECK(order_ok);
    CHECK(consumed == kItems);
    CHECK(consumed_sum == produced_sum);
}

void test_two_queues_independent() {
    spsc::Queue<int> a(2);
    spsc::Queue<int> b(2);
    CHECK(a.push(1));
    CHECK(b.push(2));
    int value = 0;
    CHECK(a.pop(value));
    CHECK(value == 1);
    CHECK(b.pop(value));
    CHECK(value == 2);
}

int main() {
    test_fifo_order();
    test_capacity_limit();
    test_wraparound();
    test_empty_pop_fails();
    test_non_power_of_two_capacity_rounds_up();
    test_moves_strings();
    test_multithreaded_ordering_and_count();
    test_two_queues_independent();

    if (failures == 0) {
        std::cout << "all tests passed\n";
        return 0;
    }
    std::cerr << failures << " check(s) failed\n";
    return 1;
}
