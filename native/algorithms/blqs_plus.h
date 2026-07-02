// SPDX-License-Identifier: MIT
// blqs_plus.h - an optimized derivative of blqs.h ("blqsort" by Christof Kaser,
// https://github.com/chkas/blqsort, MIT licensed).
//
// This is a deliberate FORK, not a rewrite: every function that is not called out
// below is copied verbatim from the original so behaviour stays identical except
// where documented. Four concrete improvements are layered onto the "cheap type"
// branchless-buffer path (blqsort/partition_large/partition_small), which the
// original README identifies as its flagship contribution:
//
//   1. Extended presortedness check: the original only detects an already-ascending
//      run in its O(n) warm-up scan. We track ascending AND descending in the same
//      pass, so a reverse-sorted input (a common real-world case) is also fixed in
//      O(n) via std::reverse instead of falling through to a full O(n log n) sort.
//
//   2. Randomized pivot-sample jitter: partition_large's median-of-medians always
//      samples the exact same fixed offsets (left+1..25, mid+/-2, right-24..0). An
//      adversary who knows this can construct input that steers every sample to a
//      worst-case pivot. We swap a handful of elements inside those sample zones
//      using a cheap xorshift RNG before sampling, so the offsets stay branch- and
//      cache-friendly but the *values* landing on them are no longer predictable.
//      This doesn't change correctness (the original already guarantees O(n log n)
//      worst case via the heapsort fallback) - it reduces how often that slower
//      fallback is actually needed on structured/adversarial input.
//
//   3. Proactive 3-way (Dutch-flag) partitioning on duplicate-heavy input: the
//      original *reacts* to a bad (imbalanced) partition by collecting duplicates
//      and retrying, and only falls back to heapsort if that second attempt is
//      still imbalanced. We add a cheap up-front strided sample (~24 probes) that
//      recognizes a dominant value *before* paying for a doomed 2-way partition
//      pass, and routes straight to a single 3-way partition instead. The equal
//      region is then skipped entirely, which is the classic fix for few-unique /
//      all-equal inputs.
//
//   4. Cache-budgeted auxiliary buffers: SWSZ/SMALLPART are fixed element counts in
//      the original, so the on-stack buffer is `count * sizeof(T)` bytes - fine for
//      an 8-byte double (matches the original's own tuning target), but a poor fit
//      for larger records where e.g. 1024 elements can mean a 32+ KB stack buffer
//      that blows past L1. We size the buffers from a fixed *byte* budget instead,
//      which reproduces the original's exact constants for 8-byte types and scales
//      down automatically for larger ones.
//
// Scope note: the BlockQuicksort fallback path used for non-"cheap" types (large or
// non-trivially-copyable T) is kept unmodified except for improvement #1, which is
// applied once at the shared entry point and so benefits both code paths.
#ifndef BLQS_PLUS_H
#define BLQS_PLUS_H

#ifndef PREFER_IF
	#if defined(__arm64__)
		#define PREFER_IF 1
	#else
		#define PREFER_IF 0
	#endif
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <type_traits>
#include <utility>

#include "common.h"

namespace blqs_plus {

constexpr int UNROLL = 16;
constexpr long BLSZ = 512;

// ---- Improvement 4: byte-budgeted buffer sizing (see file header) ----
constexpr int cache_budget_count(size_t elem_size, int target_bytes, int min_count, int max_count) {
	int c = static_cast<int>(target_bytes / (elem_size ? elem_size : 1));
	if (c < min_count) c = min_count;
	if (c > max_count) c = max_count;
	return c;
}
// 4096B/512 and 8192B/1024 are exactly what the original hard-codes for an 8-byte
// double, so behaviour for the type the original was tuned against is unchanged.
template <typename T>
constexpr int SWSZ_FOR = cache_budget_count(sizeof(T), 4096, 64, 512);
template <typename T>
constexpr int SMALLPART_FOR = cache_budget_count(sizeof(T), 8192, 128, 1024);

template <typename T, typename Compare>
static inline void sort2(T& a, T& b, Compare comp) {
	T x = a; T y = b;
	bool m = comp(x, y);
	a = m ? x : y; b = m ? y : x;
}

template<typename T, typename Compare>
static inline void sort3(T& a, T& b, T& c, Compare comp) {
	sort2(a, b, comp); sort2(b, c, comp); sort2(a, b, comp);
}

template<typename T, typename Compare>
static inline void sort4(T& a, T& b, T& c, T& d, Compare comp) {
	sort2(a, b, comp); sort2(c, d, comp); sort2(a, c, comp);
	sort2(b, d, comp); sort2(b, c, comp);
}

template<typename T, typename Compare>
static inline void sort5(T& a, T& b, T& c, T& d, T& e, Compare comp) {
	sort2(b, c, comp); sort2(d, e, comp); sort2(b, d, comp);
	sort2(a, c, comp); sort2(a, d, comp); sort2(c, e, comp);
	sort2(a, b, comp); sort2(c, d, comp); sort2(b, c, comp);
}

template<typename T, typename Compare>
static inline void sort6(T& a, T& b, T& c, T& d, T& e, T& f, Compare comp) {
	sort2(a, b, comp); sort2(c, d, comp); sort2(e, f, comp);
	sort2(a, c, comp); sort2(b, d, comp); sort2(e, f, comp);
	sort2(a, e, comp); sort2(b, f, comp); sort2(c, e, comp);
	sort2(d, f, comp); sort2(b, c, comp); sort2(d, e, comp);
	sort2(c, d, comp);
}

template<typename T, typename Compare>
static inline void sort7(T& a, T& b, T& c, T& d, T& e, T& f, T& g, Compare comp) {
	sort2(a, g, comp); sort2(c, d, comp); sort2(e, f, comp);
	sort2(a, c, comp); sort2(b, e, comp); sort2(d, g, comp);
	sort2(a, b, comp); sort2(c, f, comp); sort2(d, e, comp);
	sort2(b, c, comp); sort2(e, g, comp);
	sort2(c, d, comp); sort2(e, f, comp);
	sort2(b, c, comp); sort2(d, e, comp); sort2(f, g, comp);
}

template<typename T, typename Compare>
static inline void sort8(T& a, T& b, T& c, T& d, T& e, T& f, T& g, T& h, Compare comp) {
	sort2(a,b,comp); sort2(c,d,comp); sort2(e,f,comp); sort2(g,h,comp);
	sort2(a,c,comp); sort2(b,d,comp); sort2(e,g,comp); sort2(f,h,comp);
	sort2(b,c,comp); sort2(f,g,comp);
	sort2(a,e,comp); sort2(b,f,comp); sort2(c,g,comp); sort2(d,h,comp);
	sort2(c,e,comp); sort2(d,f,comp);
	sort2(b,c,comp); sort2(d,e,comp); sort2(f,g,comp);
}

template<typename T, typename Compare>
static inline void sort9(T& a, T& b, T& c, T& d, T& e, T& f, T& g, T& h, T& i, Compare comp) {
	sort2(a,d,comp); sort2(b,h,comp); sort2(c,f,comp); sort2(e,i,comp);
	sort2(a,h,comp); sort2(c,e,comp); sort2(d,i,comp); sort2(f,g,comp);
	sort2(a,c,comp); sort2(b,d,comp); sort2(e,f,comp); sort2(h,i,comp);
	sort2(b,e,comp); sort2(d,g,comp); sort2(f,h,comp);
	sort2(a,b,comp); sort2(c,e,comp); sort2(d,f,comp); sort2(g,i,comp);
	sort2(c,d,comp); sort2(e,f,comp); sort2(g,h,comp);
	sort2(b,c,comp); sort2(d,e,comp); sort2(f,g,comp);
}

template<typename T, typename Compare>
static inline void sort10(T& a, T& b, T& c, T& d, T& e, T& f, T& g, T& h, T& i, T& j, Compare comp) {
	sort2(a,b,comp); sort2(c,f,comp); sort2(d,g,comp); sort2(e,h,comp); sort2(i,j,comp);
	sort2(a,g,comp); sort2(b,i,comp); sort2(c,e,comp); sort2(d,j,comp); sort2(f,h,comp);
	sort2(a,c,comp); sort2(b,d,comp); sort2(e,f,comp); sort2(g,i,comp); sort2(h,j,comp);
	sort2(a,b,comp); sort2(c,h,comp); sort2(d,f,comp); sort2(e,g,comp); sort2(i,j,comp);
	sort2(b,c,comp); sort2(d,e,comp); sort2(f,g,comp); sort2(h,i,comp);
	sort2(b,d,comp); sort2(c,e,comp); sort2(f,h,comp); sort2(g,i,comp);
	sort2(c,d,comp); sort2(e,f,comp); sort2(g,h,comp);
}

template<typename T, typename Compare>
static inline void sort11(T& a, T& b, T& c, T& d, T& e, T& f, T& g, T& h, T& i, T& j, T& k, Compare comp) {
	sort2(a,j,comp); sort2(b,g,comp); sort2(c,e,comp); sort2(d,h,comp); sort2(f,i,comp);
	sort2(a,b,comp); sort2(d,f,comp); sort2(e,k,comp); sort2(g,j,comp); sort2(h,i,comp);
	sort2(b,d,comp); sort2(c,f,comp); sort2(e,h,comp); sort2(i,k,comp);
	sort2(a,e,comp); sort2(b,c,comp); sort2(d,h,comp); sort2(f,j,comp); sort2(g,i,comp);
	sort2(a,b,comp); sort2(c,g,comp); sort2(e,f,comp); sort2(h,i,comp);
	sort2(j,k,comp);
	sort2(c,e,comp); sort2(d,g,comp); sort2(f,h,comp); sort2(i,j,comp);
	sort2(b,c,comp); sort2(d,e,comp); sort2(f,g,comp); sort2(h,i,comp);
	sort2(c,d,comp); sort2(e,f,comp); sort2(g,h,comp);
}

template<typename T, typename Compare>
static inline void sort12(T& a, T& b, T& c, T& d, T& e, T& f, T& g, T& h, T& i, T& j, T& k, T& l, Compare comp) {
	sort2(a,i,comp); sort2(b,h,comp); sort2(c,g,comp); sort2(d,l,comp); sort2(e,k,comp); sort2(f,j,comp);
	sort2(a,c,comp); sort2(b,e,comp); sort2(d,f,comp); sort2(g,i,comp); sort2(h,k,comp); sort2(j,l,comp);
	sort2(a,b,comp); sort2(c,j,comp); sort2(e,h,comp); sort2(f,g,comp); sort2(k,l,comp);
	sort2(b,d,comp); sort2(c,h,comp); sort2(e,j,comp); sort2(i,k,comp);
	sort2(a,b,comp); sort2(c,d,comp); sort2(e,f,comp); sort2(g,h,comp); sort2(i,j,comp); sort2(k,l,comp);
	sort2(b,c,comp); sort2(d,f,comp); sort2(g,i,comp); sort2(j,k,comp);
	sort2(c,e,comp); sort2(d,g,comp); sort2(f,i,comp); sort2(h,j,comp);
	sort2(b,c,comp); sort2(d,e,comp); sort2(f,g,comp); sort2(h,i,comp); sort2(j,k,comp);
}
template<typename T, typename Compare>
static inline void sort13(T& a, T& b, T& c, T& d, T& e, T& f, T& g, T& h, T& i, T& j, T& k, T& l, T& m,
						  Compare comp) {
	sort2(a,m,comp); sort2(b,k,comp); sort2(c,j,comp); sort2(d,h,comp); sort2(f,l,comp); sort2(g,i,comp);
	sort2(b,g,comp); sort2(c,d,comp); sort2(e,l,comp); sort2(h,j,comp); sort2(i,k,comp);
	sort2(a,e,comp); sort2(b,c,comp); sort2(d,g,comp); sort2(h,i,comp); sort2(j,k,comp); sort2(l,m,comp);
	sort2(e,g,comp); sort2(f,j,comp); sort2(i,l,comp); sort2(k,m,comp);
	sort2(a,f,comp); sort2(d,i,comp); sort2(e,h,comp); sort2(g,l,comp); sort2(j,k,comp);
	sort2(a,b,comp); sort2(c,f,comp); sort2(g,j,comp); sort2(h,i,comp); sort2(k,l,comp);
	sort2(b,d,comp); sort2(c,e,comp); sort2(f,g,comp); sort2(j,k,comp);
	sort2(b,c,comp); sort2(d,e,comp); sort2(f,h,comp); sort2(g,i,comp);
	sort2(c,d,comp); sort2(e,f,comp); sort2(g,h,comp); sort2(i,j,comp);
	sort2(d,e,comp); sort2(f,g,comp);
}
template<typename T, typename Compare>
static inline void sort14(T& a, T& b, T& c, T& d, T& e, T& f, T& g, T& h, T& i, T& j, T& k, T& l,
						T& m, T& n, Compare comp) {
	sort2(a,b,comp); sort2(c,d,comp); sort2(e,f,comp); sort2(g,h,comp); sort2(i,j,comp); sort2(k,l,comp); sort2(m,n,comp);
	sort2(a,c,comp); sort2(b,d,comp); sort2(e,i,comp); sort2(f,j,comp); sort2(k,m,comp); sort2(l,n,comp);
	sort2(a,e,comp); sort2(b,c,comp); sort2(d,h,comp); sort2(f,i,comp); sort2(g,k,comp); sort2(j,n,comp); sort2(l,m,comp);
	sort2(a,g,comp); sort2(b,f,comp); sort2(d,j,comp); sort2(e,k,comp); sort2(h,n,comp); sort2(i,m,comp);
	sort2(c,k,comp); sort2(d,l,comp); sort2(e,g,comp); sort2(h,j,comp);
	sort2(b,d,comp); sort2(c,i,comp); sort2(f,l,comp); sort2(g,h,comp); sort2(k,m,comp);
	sort2(b,e,comp); sort2(c,g,comp); sort2(d,f,comp); sort2(h,l,comp); sort2(i,k,comp); sort2(j,m,comp);
	sort2(c,e,comp); sort2(d,g,comp); sort2(f,i,comp); sort2(h,k,comp); sort2(j,l,comp);
	sort2(d,e,comp); sort2(f,g,comp); sort2(h,i,comp); sort2(j,k,comp);
	sort2(g,h,comp);
}
template<typename T, typename Compare>
static inline void sort15(T& a, T& b, T& c, T& d, T& e, T& f, T& g, T& h, T& i, T& j, T& k, T& l,
						T& m, T& n, T& o, Compare comp) {
	sort2(b,c,comp); sort2(d,k,comp); sort2(e,o,comp); sort2(f,i,comp); sort2(g,n,comp); sort2(h,m,comp); sort2(j,l,comp);
	sort2(a,o,comp); sort2(b,f,comp); sort2(c,i,comp); sort2(d,h,comp); sort2(g,j,comp); sort2(k,m,comp); sort2(l,n,comp);
	sort2(a,h,comp); sort2(b,g,comp); sort2(c,j,comp); sort2(e,k,comp); sort2(f,l,comp); sort2(i,n,comp); sort2(m,o,comp);
	sort2(a,g,comp); sort2(c,e,comp); sort2(d,f,comp); sort2(h,l,comp); sort2(i,k,comp); sort2(j,m,comp); sort2(n,o,comp);
	sort2(a,d,comp); sort2(b,c,comp); sort2(e,h,comp); sort2(f,j,comp); sort2(g,i,comp); sort2(k,l,comp); sort2(m,n,comp);
	sort2(a,b,comp); sort2(c,d,comp); sort2(e,g,comp); sort2(h,j,comp); sort2(k,m,comp); sort2(l,n,comp);
	sort2(b,c,comp); sort2(d,f,comp); sort2(i,k,comp); sort2(l,m,comp);
	sort2(d,e,comp); sort2(f,g,comp); sort2(h,i,comp); sort2(j,k,comp);
	sort2(c,d,comp); sort2(e,f,comp); sort2(g,h,comp); sort2(i,j,comp); sort2(k,l,comp);
	sort2(f,g,comp); sort2(h,i,comp);
}
template<typename T, typename Compare>
static inline void sort16(T& a, T& b, T& c, T& d, T& e, T& f, T& g, T& h, T& i, T& j, T& k,
							T& l, T& m, T& n, T& o, T& p, Compare comp) {
	sort2(a,n,comp); sort2(b,m,comp); sort2(c,p,comp); sort2(d,o,comp); sort2(e,i,comp);
	sort2(f,g,comp); sort2(h,l,comp); sort2(j,k,comp);
	sort2(a,f,comp); sort2(b,h,comp); sort2(c,j,comp); sort2(d,e,comp); sort2(g,n,comp);
	sort2(i,o,comp); sort2(k,p,comp); sort2(l,m,comp);
	sort2(a,b,comp); sort2(c,d,comp); sort2(e,f,comp); sort2(g,i,comp); sort2(h,j,comp);
	sort2(k,l,comp); sort2(m,n,comp); sort2(o,p,comp);
	sort2(a,c,comp); sort2(b,d,comp); sort2(e,k,comp); sort2(f,l,comp); sort2(g,h,comp);
	sort2(i,j,comp); sort2(m,o,comp); sort2(n,p,comp);
	sort2(b,c,comp); sort2(d,m,comp); sort2(e,g,comp); sort2(f,h,comp); sort2(i,k,comp);
	sort2(j,l,comp); sort2(n,o,comp);
	sort2(b,e,comp); sort2(c,g,comp); sort2(f,i,comp); sort2(h,k,comp); sort2(j,n,comp);
	sort2(l,o,comp);
	sort2(c,e,comp); sort2(d,g,comp); sort2(j,m,comp); sort2(l,n,comp);
	sort2(d,f,comp); sort2(g,i,comp); sort2(h,j,comp); sort2(k,m,comp);
	sort2(d,e,comp); sort2(f,g,comp); sort2(h,i,comp); sort2(j,k,comp); sort2(l,m,comp);
	sort2(g,h,comp); sort2(i,j,comp);
}

template<typename T, typename Compare>
static inline void sorting_network(T* l, int partsz_min1, Compare comp) {
	switch (partsz_min1) {
	case 0: break;
	case 1:  sort2(l[0], l[1], comp); break;
	case 2:  sort3(l[0], l[1], l[2], comp); break;
	case 3:  sort4(l[0], l[1], l[2], l[3], comp); break;
	case 4:  sort5(l[0], l[1], l[2], l[3], l[4], comp); break;
	case 5:  sort6(l[0], l[1], l[2], l[3], l[4], l[5], comp); break;
	case 6:  sort7(l[0], l[1], l[2], l[3], l[4], l[5], l[6], comp); break;
	case 7:  sort8(l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7], comp); break;
	case 8:  sort9(l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7],
		l[8], comp); break;
	case 9:  sort10(l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7],
		 l[8], l[9], comp); break;
	case 10: sort11(l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7],
		l[8], l[9], l[10], comp); break;
	case 11: sort12(l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7],
		l[8], l[9], l[10], l[11], comp); break;
	case 12: sort13(l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7],
		l[8], l[9], l[10], l[11], l[12], comp); break;
	case 13: sort14(l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7],
		l[8], l[9], l[10], l[11], l[12], l[13], comp); break;
	case 14: sort15(l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7],
		l[8], l[9], l[10], l[11], l[12], l[13], l[14], comp); break;
	case 15: sort16(l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7],
		l[8], l[9], l[10], l[11], l[12], l[13], l[14], l[15], comp); break;
	default: break;
	}
}

template<typename T, typename Compare>
void heap_sort(T* left, T* right, Compare comp) {
	bench::heap_sort_fb(left, right, comp);
}

template<typename T, typename Compare>
static inline void med5(T& a, T& b, T& c, T& d, T& e, Compare comp) {
	sort2(a, b, comp); sort2(c, d, comp);
	sort2(a, c, comp); sort2(b, d, comp);
	sort2(b, c, comp); sort2(c, e, comp);
	sort2(b, c, comp);
}

template<typename T, typename Compare>
static inline void med7(T& a, T& b, T& c, T& d, T& e, T& f, T& g, Compare comp) {
	sort2(a, b, comp); sort2(c, d, comp); sort2(a, c, comp);
	sort2(b, d, comp); sort2(b, c, comp); sort2(e, f, comp);
	sort2(e, g, comp); sort2(a, e, comp);
	sort2(b, f, comp); sort2(c, g, comp); sort2(b, e, comp);
	sort2(c, e, comp);
	sort2(d, f, comp); sort2(d, e, comp);
}

// ---- Improvement 2: RNG used solely to jitter median-of-medians sample offsets ----
inline bench::XorShift64& jitter_rng() {
	static thread_local bench::XorShift64 rng(bench::entropy_seed());
	return rng;
}

// Swaps a handful of elements inside the zones that partition_large samples from
// (left+[1,25], mid+/-2, right-[0,24]) before it runs. Doesn't change what gets
// sampled (still the same offsets, still branch-/cache-friendly) - only which
// values happen to sit there, which is what defeats a fixed-offset adversarial
// input. Safe for any partition size handled by partition_large (always > 1024).
template <typename T>
static inline void jitter_samples(T* left, T* right) {
	auto& rng = jitter_rng();
	for (int k = 0; k < 3; k++) {
		ptrdiff_t a = 1 + static_cast<ptrdiff_t>(rng.bounded(25));
		ptrdiff_t b = 1 + static_cast<ptrdiff_t>(rng.bounded(25));
		std::swap(left[a], left[b]);
	}
	for (int k = 0; k < 3; k++) {
		ptrdiff_t a = static_cast<ptrdiff_t>(rng.bounded(25));
		ptrdiff_t b = static_cast<ptrdiff_t>(rng.bounded(25));
		std::swap(right[-a], right[-b]);
	}
	T* mid = left + (right - left) / 2;
	ptrdiff_t ma = static_cast<ptrdiff_t>(rng.bounded(5)) - 2;
	ptrdiff_t mb = static_cast<ptrdiff_t>(rng.bounded(5)) - 2;
	std::swap(mid[ma], mid[mb]);
}

template<typename T, typename Compare>
static T* partition_small(T* left, T* right, Compare comp) {
	T* outerleft = left;
	T* pivp = left + 8;

	T piv = *pivp;
	T l1 = left[1], l2 = left[2], l3 = left[3];
	T r2 = right[-2], r1 = right[-1], r0 = *right;
	med7(l1, l2, l3, piv, r2, r1, r0, comp);
	left[1] = l1; left[2] = l2; left[3] = l3;
	right[-2] = r2; right[-1] = r1; *right = r0;
	left += 4;
	right -= 3;

	*pivp = *outerleft;
	constexpr int SMALLPART = SMALLPART_FOR<T>;
	T swbuf[SMALLPART];
	T *sw = swbuf, *lwr = left;

	while (right - left >= UNROLL) for (int i = UNROLL; i--;) {
#if PREFER_IF
		T x = *left++;
		if (comp(x, piv)) *lwr++ = x;
		else *sw++ = x;
#else
		int h = comp(*left, piv);
		*lwr = *sw = *left++;
		lwr += h; sw += !h;
#endif
	}
	while (left <= right) {
#if PREFER_IF
		T x = *left++;
		if (comp(x, piv)) *lwr++ = x;
		else *sw++ = x;
#else
		int h = comp(*left, piv);
		*lwr = *sw = *left++;
		lwr += h; sw += !h;
#endif
	}
	std::memcpy(lwr, swbuf, (sw - swbuf) * sizeof(T));
	lwr -= 1;
	*outerleft = *lwr;
	*lwr = piv;
	return lwr;
}

template<typename T, typename Compare>
static T* partition_large(T* left, T* right, Compare comp) {
	jitter_samples(left, right); // Improvement 2

	T* outerleft = left;
	T* pivp = left + (right - left) / 2;

	T piv = *pivp;
	med5(left[1], left[2], left[3], left[4], left[5], comp);
	med5(left[11], left[12], left[13], left[14], left[15], comp);
	med5(left[21], left[22], left[23], left[24], left[25], comp);
	med5(pivp[-2], pivp[-1], piv, pivp[1], pivp[2], comp);
	med5(right[-24], right[-23], right[-22], right[-21], right[-20], comp);
	med5(right[-14], right[-13], right[-12], right[-11], right[-10], comp);
	med5(right[-4], right[-3], right[-2], right[-1], right[0], comp);
	med7(left[3], left[13], left[23], piv, right[-22], right[-12], right[-2], comp);

	left += 1;
	*pivp = *outerleft;

	constexpr int SWSZ = SWSZ_FOR<T>;
	T swbuf[SWSZ];
	T *lwr = left, *rwr = right, *sw = swbuf;

	while (UNROLL < SWSZ - (sw - swbuf) && left < right - UNROLL) {
		ptrdiff_t avail = std::min(right - left, SWSZ - (sw - swbuf));
		T* endp = right - avail;
		while (right > endp + UNROLL) {
			for (int i = UNROLL; i--;) {
#if PREFER_IF
				T x = *right--;
				if (comp(x, piv)) *sw++ = x;
				else *rwr-- = x;
#else
				int h = comp(*right, piv);
				*rwr = *sw = *right--;
				rwr -= !h; sw += h;
#endif
			}
		}
	}

	while (right - left >= UNROLL &&
			(rwr - right > UNROLL || left - lwr > UNROLL)) {

		while (rwr - right > UNROLL && right - left >= UNROLL) {
			for (int i = UNROLL; i--;) {
#if PREFER_IF
				T x = *left++;
				if (comp(x, piv)) *lwr++ = x;
				else *rwr-- = x;
#else
				int h = comp(*left, piv);
				*lwr = *rwr = *left++;
				lwr += h; rwr -= !h;
#endif
			}
		}
		while (left - lwr > UNROLL && right - left >= UNROLL) {
			for (int i = UNROLL; i--;) {
#if PREFER_IF
				T x = *right--;
				if (comp(x, piv)) *lwr++ = x;
				else *rwr-- = x;
#else
				int h = comp(*right, piv);
				*rwr = *lwr = *right--;
				rwr -= !h; lwr += h;
#endif
			}
		}
	}
	while ((lwr < left||rwr > right) && left <= right) {
		while (rwr > right && left <= right) {
			T x = *left++;
			if (comp(x, piv)) *lwr++ = x;
			else *rwr-- = x;
		}
		while (lwr < left && left <= right) {
			T x = *right--;
			if (comp(x, piv)) *lwr++ = x;
			else *rwr-- = x;
		}
	}
	while (left <= right && !comp(*right, piv)) {
		right--;
		rwr--;
	}
	std::memcpy(lwr, swbuf, (sw - swbuf) * sizeof(T));
	*outerleft = *rwr;
	*rwr = piv;
	return rwr;
}

template<typename T, typename Compare>
void smallsort(T* left, T* right, Compare comp) {
	while (right - left > 15) {
		T* mid = partition_small(left, right, comp);
		smallsort(left, mid - 1, comp);
		left = mid + 1;
	}
	sorting_network(left, right - left, comp);
}

// ---- Improvement 3: cheap strided probe that recognizes a dominant value before
//      committing to a (likely doomed) 2-way partition pass ----
template <typename T, typename Compare>
static bool sample_suggests_duplicates(T* left, T* right, const T& candidate, Compare comp) {
	constexpr int SAMPLES = 24;
	ptrdiff_t span = right - left;
	ptrdiff_t stride = std::max<ptrdiff_t>(1, span / SAMPLES);
	int equal = 0, total = 0;
	for (T* p = left; p <= right && total < SAMPLES; p += stride, total++) {
		if (!comp(*p, candidate) && !comp(candidate, *p)) equal++;
	}
	// >= 75% of the probe must equal the candidate: only near-degenerate inputs
	// (dominant single value) take the branchy 3-way path - moderate duplicate
	// counts are handled better by the original's branchless partition plus its
	// reactive duplicate collection.
	return total > 0 && equal * 4 >= total * 3;
}

template<typename T, typename Compare>
void blqsort(T* left, T* right, Compare comp) {
	while (1) {
		ptrdiff_t partszm1 = right - left;
		if (partszm1 <= SMALLPART_FOR<T>) break;

		T* pivp0 = left + partszm1 / 2;
		if (sample_suggests_duplicates(left, right, *pivp0, comp)) {
			T pivot_val = *pivp0;
			auto pr = bench::partition_three_way(left, right, pivot_val, comp);
			T* lt = pr.first;
			T* gt = pr.second;
			ptrdiff_t szl = lt - left;
			ptrdiff_t szr = right - gt;
			if (szl <= szr) {
				if (lt > left) blqsort(left, lt - 1, comp);
				if (gt >= right) return;
				left = gt + 1;
			} else {
				if (gt < right) blqsort(gt + 1, right, comp);
				if (lt <= left) return;
				right = lt - 1;
			}
			continue;
		}

		T* mid = partition_large(left, right, comp);

		if (mid - left < partszm1 / 16) {
			if (mid > left) blqsort(left, mid - 1, comp);
			T piv = *mid;
			mid += 1;
			// collect duplicates
			for (T* p = mid; p <= right; p++) {
				if (!comp(piv, *p)) {
					std::swap(*mid, *p);
					mid++;
				}
			}
			left = mid;
			if (right - left < SMALLPART_FOR<T>) break;

			// second chance before fallback to heapsort
			mid = partition_large(left, right, comp);
			if (mid - left < partszm1 / 16) {
				if (mid > left) heap_sort(left, mid - 1, comp);
				if (mid < right) heap_sort(mid + 1, right, comp);
				return;
			}
		}
		if (mid - left < right - mid) {
			blqsort(left, mid - 1, comp);
			left = mid + 1;
		}
		else {
			blqsort(mid + 1, right, comp);
			right = mid - 1;
		}
	}
	smallsort(left, right, comp);
}

template <typename T, typename Compare>
static inline void insert_sort(T* left, T* right, Compare comp) {
	bench::insertion_sort(left, right, comp);
}

template <typename T, typename Compare>
static inline void med3(T* a, T* b, T* c, Compare comp) {
	bench::median3(a, b, c, comp);
}

// Based on BlockQuicksort by Edelkamp and Weiss, unchanged from the original blqs.h
// (see file header: improvements 2-4 target the branchless-buffer path above, which
// is what the original's own README benchmarks and calls out as the novel part).
template <typename T, typename Compare>
void block_qsort(T* left0, T* right0, Compare comp) {

	while (right0 - left0 > 16) {

		size_t sizem1 = right0 - left0;
		T* mid = left0 + sizem1 / 2;

		T* left = left0 + 1;
		T* right = right0;

		if (sizem1 > 64) {
			med3(left, left + 1, left + 2, comp);
			med3(mid - 1, mid, mid + 1, comp);
			med3(right - 2, right - 1, right, comp);
			med3(left + 1, mid, right - 1, comp);
		}
		else {
			med3(left, mid, right, comp);
			left += 1;
			right -= 1;
		}

		T pivot = std::move(*mid);
		*mid = std::move(*left0);

		T* left_p[BLSZ];
		T* right_p[BLSZ];

		int nleft = 0;
		int nright = 0;
		int left_offs = 0, right_offs = 0;	// Initialization to satisfy sanitizers

		while (right >= left) {
			int blsz = std::min(BLSZ, right - left + 1);
			if (nleft == 0) {
				for (T* endl = left + blsz; left < endl; left++) {
					left_p[nleft] = left;
					nleft += !comp(*left, pivot);
				}
				left_offs = 0;
			}
			else {
				for (T* endr = right - blsz; right > endr; right--) {
					right_p[nright] = right;
					nright += !comp(pivot, *right);
				}
				right_offs = 0;
			}
			int nswaps = std::min(nleft, nright);
			for (int k = 0; k < nswaps; k++) {
				std::iter_swap(left_p[left_offs], right_p[right_offs]);
				left_offs++;
				right_offs++;
			}
			nleft -= nswaps;
			nright -= nswaps;
		}
		if (nleft) {
			for (int k = left_offs + nleft - 1; k >= left_offs; k--, right--) {
				std::iter_swap(left_p[k], right);
			}
		}
		else {
			for (int k = right_offs + nright - 1; k >= right_offs; k--, left++) {
				std::iter_swap(right_p[k], left);
			}
			right = left - 1;
		}
		*left0 = std::move(*right);
		*right = std::move(pivot);

		ptrdiff_t szl = right - left0;
		ptrdiff_t szr = right0 - right;
		ptrdiff_t szmin = (szl < szr) ? szl : szr;

		if (szmin * 16 < right0 - left0) {
			if (right > left0) heap_sort(left0, right - 1, comp);
			if (right < right0) heap_sort(right + 1, right0, comp);
			return;
		}
		if (szl < szr) {
			block_qsort(left0, right - 1, comp);
			left0 = right + 1;
		} else {
			block_qsort(right + 1, right0, comp);
			right0 = right - 1;
		}
	}
	insert_sort(left0, right0, comp);
}

template <typename T, typename Compare = std::less<T>>
void sort(T* first, T* last, Compare comp = Compare()) {

	if (last - first < 2) return;

	// Improvement 1: presortedness check in two phases, so the common paths cost
	// exactly what the original's single ascending scan costs. Phase 1 is the
	// original's non-descending scan; only if it fails at the very first pair
	// (i.e. the input STARTS descending) is a full descending scan worth trying.
	{
		T* p = first + 1;
		while (p < last && !comp(*p, *(p - 1))) p++;
		if (p == last) return; // already non-descending (covers all-equal too)
		if (p == first + 1) {
			T* q = first + 1;
			while (q < last && !comp(*(q - 1), *q)) q++;
			if (q == last) { std::reverse(first, last); return; }
		}
	}

	constexpr bool cheap =
		std::is_trivially_copyable_v<T> &&
		std::is_trivially_default_constructible_v<T> &&
		sizeof(T) <= 16;

	if constexpr (cheap) {
		blqsort(first, last - 1, comp);
	}
	else {
		block_qsort(first, last - 1, comp);
	}
}

} // namespace blqs_plus
#endif
