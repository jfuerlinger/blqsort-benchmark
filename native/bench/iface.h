// SPDX-License-Identifier: MIT
// iface.h - the bridge between the benchmark harness and the algorithm
// translation units. The two vendored blqsort headers (single- and
// multi-threaded) both define the same symbols in namespace blqs, so they must
// live in separate TUs; this header declares plain overloaded entry points per
// (algorithm, element type) that those TUs implement.
#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "../algorithms/common.h"

#define BENCH_DECLARE_ALGO(fn) \
	void fn(double*, double*); \
	void fn(int32_t*, int32_t*); \
	void fn(bench::Record*, bench::Record*); \
	uint64_t fn##_counted(double*, double*); \
	uint64_t fn##_counted(int32_t*, int32_t*); \
	uint64_t fn##_counted(bench::Record*, bench::Record*);

BENCH_DECLARE_ALGO(run_std_sort)
BENCH_DECLARE_ALGO(run_blqs)
BENCH_DECLARE_ALGO(run_blqs_mt)
BENCH_DECLARE_ALGO(run_blqs_plus)
BENCH_DECLARE_ALGO(run_dual_pivot)
BENCH_DECLARE_ALGO(run_three_way)
BENCH_DECLARE_ALGO(run_pdq)
BENCH_DECLARE_ALGO(run_par_qs)

#undef BENCH_DECLARE_ALGO

struct AlgoInfo {
	const char* name;      // stable id used in CLI/JSON
	const char* label;     // human-readable dashboard label
	bool multithreaded;
};

inline const std::vector<AlgoInfo>& all_algos() {
	static const std::vector<AlgoInfo> algos = {
		{"std_sort",   "std::sort (Referenz)",        false},
		{"blqs",       "blqsort (Original)",          false},
		{"blqs_mt",    "blqsort MT (Original)",       true},
		{"blqs_plus",  "blqs+ (optimiert)",           false},
		{"dual_pivot", "Dual-Pivot (Yaroslavskiy)",   false},
		{"three_way",  "3-Wege (Dutch Flag)",         false},
		{"pdq",        "PDQ (pattern-defeating)",     false},
		{"par_qs",     "Parallel (Fork-Join)",        true},
	};
	return algos;
}

template <typename T>
inline void run_sort(const std::string& algo, T* first, T* last) {
	if (algo == "std_sort") return run_std_sort(first, last);
	if (algo == "blqs") return run_blqs(first, last);
	if (algo == "blqs_mt") return run_blqs_mt(first, last);
	if (algo == "blqs_plus") return run_blqs_plus(first, last);
	if (algo == "dual_pivot") return run_dual_pivot(first, last);
	if (algo == "three_way") return run_three_way(first, last);
	if (algo == "pdq") return run_pdq(first, last);
	if (algo == "par_qs") return run_par_qs(first, last);
	throw std::invalid_argument("unknown algorithm: " + algo);
}

template <typename T>
inline uint64_t run_sort_counted(const std::string& algo, T* first, T* last) {
	if (algo == "std_sort") return run_std_sort_counted(first, last);
	if (algo == "blqs") return run_blqs_counted(first, last);
	if (algo == "blqs_mt") return run_blqs_mt_counted(first, last);
	if (algo == "blqs_plus") return run_blqs_plus_counted(first, last);
	if (algo == "dual_pivot") return run_dual_pivot_counted(first, last);
	if (algo == "three_way") return run_three_way_counted(first, last);
	if (algo == "pdq") return run_pdq_counted(first, last);
	if (algo == "par_qs") return run_par_qs_counted(first, last);
	throw std::invalid_argument("unknown algorithm: " + algo);
}
