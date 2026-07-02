// SPDX-License-Identifier: MIT
// test_correctness.cpp - exhaustive correctness gate, run before any benchmark.
// Every algorithm x element type x distribution x size combination must produce
// output that is (a) sorted and (b) a permutation of the input (verified against
// an independently sorted key array). Sizes concentrate on boundary values of
// the algorithms' internal thresholds (sorting-network limit 16, insertion
// cutoffs 24/32, buffer sizes 512/1024, block size 512, parallel grain 65536,
// blqs_mt thread threshold 1e6).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../algorithms/common.h"
#include "../algorithms/generators.hpp"
#include "iface.h"

using bench::Record;

template <typename T> T from_key(int64_t k);
template <> double from_key<double>(int64_t k) { return static_cast<double>(k); }
template <> int32_t from_key<int32_t>(int64_t k) { return static_cast<int32_t>(k); }
template <> Record from_key<Record>(int64_t k) {
	Record r;
	r.key = k;
	std::memset(r.payload, 0xCD, sizeof r.payload);
	return r;
}

inline int64_t key_of(double v) { return static_cast<int64_t>(v); }
inline int64_t key_of(int32_t v) { return v; }
inline int64_t key_of(const Record& r) { return r.key; }

static int failures = 0;
static int checks = 0;

template <typename T>
static void check_one(const std::string& algo, bench::Dist dist, size_t n, uint64_t seed,
					   const char* type_name) {
	std::vector<int64_t> keys = bench::generate_keys(dist, n, seed);
	std::vector<T> data(n);
	for (size_t i = 0; i < n; i++) data[i] = from_key<T>(keys[i]);

	std::vector<int64_t> ref = keys;
	std::sort(ref.begin(), ref.end());

	run_sort(algo, data.data(), data.data() + n);
	checks++;

	for (size_t i = 0; i < n; i++) {
		if (key_of(data[i]) != ref[i]) {
			failures++;
			printf("FAIL %-10s %-7s %-13s n=%zu (first mismatch at %zu)\n", algo.c_str(), type_name,
				   bench::dist_name(dist), n, i);
			return;
		}
	}
}

template <typename T>
static void check_type(const char* type_name) {
	static const size_t small_sizes[] = {0,  1,  2,  3,   5,   8,    15,   16,   17,    31,   32,
										  33, 63, 100, 127, 128, 129,  511,  512,  513,   1000, 1023,
										  1024, 1025, 4096, 10000, 65537, 300000};
	static const size_t big_sizes[] = {2500000};

	for (const auto& info : all_algos()) {
		for (bench::Dist d : bench::all_dists()) {
			uint64_t seed = 1234;
			for (size_t n : small_sizes) check_one<T>(info.name, d, n, seed++, type_name);
		}
		// The blqs_mt thread spawn threshold is 1e6 elements; cover it for the
		// distributions with distinct shapes but keep runtime reasonable.
		for (bench::Dist d : {bench::Dist::Random, bench::Dist::FewUnique, bench::Dist::Descending,
							   bench::Dist::OrganPipe}) {
			for (size_t n : big_sizes) check_one<T>(info.name, d, n, 99, type_name);
		}
		printf("  %-10s %s ok\n", info.name, type_name);
		fflush(stdout);
	}
}

int main() {
	printf("correctness gate: all algorithms x types x distributions x sizes\n");
	check_type<double>("double");
	check_type<int32_t>("int32");
	check_type<Record>("record");
	printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
