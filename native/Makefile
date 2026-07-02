# Benchmark suite build. `make test` must pass before `make bench` results count.
CXX ?= clang++
CXXFLAGS ?= -std=c++17 -O3 -Wall -Wextra -pthread
SAN_FLAGS = -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -pthread
INC = -Ialgorithms -I../vendor/blqsort/cpp -Ibench

ALGO_SRCS = bench/algo_std_and_new.cpp bench/algo_blqs.cpp bench/algo_blqs_mt.cpp
HDRS = algorithms/*.h algorithms/*.hpp bench/iface.h ../vendor/blqsort/cpp/blqs.h ../vendor/blqsort/cpp/blqs_thr.h

all: build/bench build/correctness

build/bench: bench/bench_main.cpp $(ALGO_SRCS) $(HDRS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(INC) -o $@ bench/bench_main.cpp $(ALGO_SRCS)

build/correctness: bench/test_correctness.cpp $(ALGO_SRCS) $(HDRS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(INC) -o $@ bench/test_correctness.cpp $(ALGO_SRCS)

build/correctness_san: bench/test_correctness.cpp $(ALGO_SRCS) $(HDRS)
	@mkdir -p build
	$(CXX) $(SAN_FLAGS) $(INC) -o $@ bench/test_correctness.cpp $(ALGO_SRCS)

test: build/correctness
	./build/correctness

test-san: build/correctness_san
	./build/correctness_san

clean:
	rm -rf build

.PHONY: all test test-san clean
