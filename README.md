# spsc-queue

A lock-free single-producer / single-consumer ring buffer in C++17. One thread
pushes, one thread pops, no mutex anywhere - and it moves 20 million items in
about 0.12 seconds.

```
$ make bench
capacity:    4096 slots
items:       20000000
elapsed:     0.119176 s
throughput:  167.819 million items/s
per item:    5.95881 ns
```

## What it does

- A bounded FIFO queue with `push`, `pop`, `size`, `empty`, `capacity`.
- `push` returns `false` when full and `pop` returns `false` when empty - no
  blocking, no waiting, the caller decides what to do.
- Capacity is rounded up to a power of two so wrapping is a bitmask instead of
  a modulo.
- Works with move-only-friendly types: `push(T&&)` and `pop(T&)` move values in
  and out, so a `std::string` does not get copied.
- 8 tests including a 1,000,000-item two-thread run that checks order, count
  and checksum.

## How it works

```
producer thread                                consumer thread
   push(v):                                       pop(out):
     tail = tail_ (relaxed)                         head = head_ (relaxed)
     head = head_ (acquire)   ───────────▶          tail = tail_ (acquire)   ◀───
     if full -> false                               if empty -> false
     buffer[tail & mask] = v                        out = buffer[head & mask]
     tail_ = tail + 1 (release)                     head_ = head + 1 (release)
```

Four decisions carry the whole design:

**One writer per index.** `tail_` is written only by the producer and `head_`
only by the consumer. There is no read-modify-write on shared state, so no
compare-and-swap loop and no contention - only the question of what order the
two threads see each other's writes in.

**The memory orders are the correctness argument.** The producer stores the new
`tail_` with `release` after writing the value, so the value is visible before
the index that exposes it. The consumer loads `tail_` with `acquire`, so if it
sees the new index it also sees the value. The reverse pair does the same job
for freeing a slot. Using `seq_cst` everywhere would also be correct, and would
also cost more on weakly ordered hardware (ARM) - the acquire/release pairs are
the minimum that is still right.

**Cache-line padding.** `head_` and `tail_` are `alignas(64)`, on separate
lines. Without it both threads write into the same cache line and every push
invalidates the consumer's copy: that false sharing is usually worse than the
algorithm it surrounds. This is the kind of thing that makes a "lock-free"
queue slower than a mutex if you skip it.

**Power-of-two capacity.** `index & mask` replaces `index % capacity`, and the
capacity is rounded up on construction so the mask is always valid. It costs at
most a factor of two in memory and saves a division on the hot path.

## Key files

| File | What is inside |
| --- | --- |
| `include/spsc_queue.hpp` | The whole queue: `spsc::Queue<T>` with padded atomics and the push/pop fast paths. |
| `tests/test_queue.cpp` | 8 tests: FIFO order, capacity limit, wrap-around, empty pop, capacity rounding, moves, two-thread 1M items, independent queues. |
| `bench/bench.cpp` | Throughput measurement: 20 million items through a 4096-slot queue. |
| `Makefile` | `make test`, `make bench`, `make clean`. |

## How to run

Needs a C++17 compiler (tested with g++ 11). Nothing to install.

```bash
make test     # build and run the tests
make bench    # build and run the benchmark
make clean
```

## What I learned

- **"Lock-free" is mostly a memory-ordering argument.** The data structure is
  twelve lines. Getting it right means knowing why each load and store has the
  ordering it has, and what would break with a `relaxed` where an `acquire`
  belongs (the consumer could read a stale value out of a slot it thinks is
  ready).
- **False sharing can eat the win.** Two counters on one cache line make two
  threads ping-pong that line on every operation. Padding them to separate
  lines is a one-word change with a large effect.
- **A bounded queue needs a policy for "full".** Returning `false` keeps the
  queue honest; blocking turns it into a synchronisation point and hides
  backpressure. The producer in the test spins with `yield()` so the consumer
  gets scheduled - the simplest correct policy for a demo.
- **The tests have to be concurrent to mean anything.** A single-threaded FIFO
  test passes for a broken queue. The 1M-item two-thread test checks order,
  count and sum together, which is what catches a missing release.

## Limits and next steps

- Exactly one producer and one consumer: it is not a general MPMC queue.
- `T` must be default-constructible (the buffer is a `unique_ptr<T[]>`).
- No blocking `push`/`pop` variants and no timeouts.
- Not tested on ARM or with ThreadSanitizer in CI yet - both would be worth
  adding, since the memory orders matter more there.
- Next steps: a `wait()`/`notify()` wrapper for a blocking queue, a
  ThreadSanitizer target in the Makefile, and a comparison benchmark against
  `std::mutex` + `std::condition_variable` and against a `boost::lockfree`
  queue.

## AI assistance

Built with an AI pair programmer (Instinct) writing code, tests, benchmark and
this README alongside me. The design, the measurements and running the suite
were done in the same session. Treat it as AI-assisted work, not purely
hand-written code.
