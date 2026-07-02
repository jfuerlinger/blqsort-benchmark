// SPDX-License-Identifier: MIT
// algo_blqs_mt.cpp - entry points for the ORIGINAL multi-threaded blqsort,
// vendored unmodified from https://github.com/chkas/blqsort (MIT).
//
// blqs_thr.h reuses namespace blqs with different definitions than blqs.h, so
// including both in one program would be an ODR violation. The macro below
// renames the namespace token to blqs_mt_impl for this TU only; the header
// contains the identifier "blqs" solely in its namespace declaration, so the
// rename is safe.
#include <atomic>
#include <functional>

#define blqs blqs_mt_impl
#include "blqs_thr.h"
#undef blqs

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

BENCH_DEFINE_ALGO(run_blqs_mt, blqs_mt_impl::sort)
