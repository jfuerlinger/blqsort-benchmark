// SPDX-License-Identifier: MIT
// algo_std_and_new.cpp - entry points for std::sort and the algorithms written
// for this project. The vendored blqsort headers live in their own TUs (see
// iface.h for why).
#include <algorithm>
#include <atomic>
#include <functional>

#include "../algorithms/blqs_plus.h"
#include "../algorithms/dual_pivot_qsort.h"
#include "../algorithms/parallel_qsort.h"
#include "../algorithms/pdq_qsort.h"
#include "../algorithms/three_way_qsort.h"
#include "iface.h"

#define BENCH_DEFINE_ALGO(fn, CALL) \
	void fn(double* f, double* l) { CALL(f, l, std::less<double>{}); } \
	void fn(int32_t* f, int32_t* l) { CALL(f, l, std::less<int32_t>{}); } \
	void fn(bench::Record* f, bench::Record* l) { CALL(f, l, std::less<bench::Record>{}); } \
	uint64_t fn##_counted(double* f, double* l) { \
		std::atomic<uint64_t> c{0}; \
		CALL(f, l, (bench::CountingCompare<std::less<double>>{std::less<double>{}, &c})); \
		return c.load(); } \
	uint64_t fn##_counted(int32_t* f, int32_t* l) { \
		std::atomic<uint64_t> c{0}; \
		CALL(f, l, (bench::CountingCompare<std::less<int32_t>>{std::less<int32_t>{}, &c})); \
		return c.load(); } \
	uint64_t fn##_counted(bench::Record* f, bench::Record* l) { \
		std::atomic<uint64_t> c{0}; \
		CALL(f, l, (bench::CountingCompare<std::less<bench::Record>>{std::less<bench::Record>{}, &c})); \
		return c.load(); }

BENCH_DEFINE_ALGO(run_std_sort, std::sort)
BENCH_DEFINE_ALGO(run_blqs_plus, blqs_plus::sort)
BENCH_DEFINE_ALGO(run_dual_pivot, dpqs::sort)
BENCH_DEFINE_ALGO(run_three_way, twqs::sort)
BENCH_DEFINE_ALGO(run_pdq, pdqs::sort)
BENCH_DEFINE_ALGO(run_par_qs, parqs::sort)
