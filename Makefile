CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pthread -Iinclude

.PHONY: all test bench clean

all: test

build/queue_test: tests/test_queue.cpp include/spsc_queue.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/test_queue.cpp -o $@

build/bench: bench/bench.cpp include/spsc_queue.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) bench/bench.cpp -o $@

test: build/queue_test
	./build/queue_test

bench: build/bench
	./build/bench

clean:
	rm -rf build
