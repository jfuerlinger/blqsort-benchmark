// SPDX-License-Identifier: MIT
// common.h - shared utilities for the sorting benchmark suite:
// timing, memory measurement, a counting comparator, and small
// textbook building blocks (heapsort fallback, insertion sort,
// median-of-3) reused by several quicksort variants.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <sys/resource.h>
#include <utility>

namespace bench {

// ---- Wall-clock timing ----
struct Timer {
	std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
	double elapsed_s() const {
		return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	}
};

// ---- Peak resident set size in bytes (getrusage differs in unit between platforms) ----
inline uint64_t peak_rss_bytes() {
	struct rusage ru;
	getrusage(RUSAGE_SELF, &ru);
#if defined(__APPLE__)
	return static_cast<uint64_t>(ru.ru_maxrss); // already bytes on macOS/BSD
#else
	return static_cast<uint64_t>(ru.ru_maxrss) * 1024ULL; // KiB on Linux
#endif
}

inline double cpu_time_s() {
	struct rusage ru;
	getrusage(RUSAGE_SELF, &ru);
	auto to_s = [](const timeval& tv) { return tv.tv_sec + tv.tv_usec / 1e6; };
	return to_s(ru.ru_utime) + to_s(ru.ru_stime);
}

// ---- Comparator wrapper that counts invocations (thread-safe, for the parallel variant) ----
template <typename Compare>
struct CountingCompare {
	Compare comp;
	std::atomic<uint64_t>* counter;
	CountingCompare(Compare c, std::atomic<uint64_t>* ctr) : comp(c), counter(ctr) {}
	template <typename T>
	bool operator()(const T& a, const T& b) const {
		counter->fetch_add(1, std::memory_order_relaxed);
		return comp(a, b);
	}
};

// ---- Textbook binary heap sort: O(n log n) worst case, used as the introsort-style
//      safety net so every variant below has a guaranteed non-quadratic worst case.
//      Names carry a _fb (fallback) suffix: the vendored blqsort headers call
//      heap_sort/heap_sift_down unqualified, and since Record/CountingCompare live
//      in this namespace, ADL would otherwise make those calls ambiguous. ----
template <typename T, typename Compare>
inline void sift_down_fb(T* left, ptrdiff_t n, ptrdiff_t j, T& k, Compare& comp) {
	while (j * 2 + 1 < n) {
		ptrdiff_t child = j * 2 + 1;
		if (child + 1 < n && comp(left[child], left[child + 1])) child++;
		if (!comp(k, left[child])) break;
		left[j] = std::move(left[child]);
		j = child;
	}
	left[j] = std::move(k);
}

template <typename T, typename Compare>
void heap_sort_fb(T* left, T* right, Compare comp) {
	ptrdiff_t n = right - left + 1;
	if (n < 2) return;
	for (ptrdiff_t i = n / 2;;) {
		if (i > 0) {
			i--;
			T k = std::move(left[i]);
			sift_down_fb(left, n, i, k, comp);
		} else {
			n--;
			if (n == 0) return;
			T k = std::move(left[n]);
			left[n] = std::move(left[0]);
			sift_down_fb(left, n, 0, k, comp);
		}
	}
}

// Guarded insertion sort (base case for all variants below a small-n cutoff).
template <typename T, typename Compare>
inline void insertion_sort(T* left, T* right, Compare comp) {
	for (T* i = left + 1; i <= right; i++) {
		T key = std::move(*i);
		T* j = i;
		while (j > left && comp(key, *(j - 1))) {
			*j = std::move(*(j - 1));
			j--;
		}
		*j = std::move(key);
	}
}

template <typename T, typename Compare>
inline void median3(T* a, T* b, T* c, Compare comp) {
	if (comp(*b, *a)) std::swap(*a, *b);
	if (comp(*c, *a)) std::swap(*a, *c);
	if (comp(*c, *b)) std::swap(*b, *c);
}

// Dijkstra Dutch-flag partition on a closed range: afterwards
// [left, lt) < pivot, [lt, gt] == pivot, (gt, right] > pivot.
// The pivot is taken by value so it survives the element moves.
template <typename T, typename Compare>
inline std::pair<T*, T*> partition_three_way(T* left, T* right, T pivot, Compare comp) {
	T* lt = left;
	T* i = left;
	T* gt = right;
	while (i <= gt) {
		if (comp(*i, pivot)) {
			std::iter_swap(lt++, i++);
		} else if (comp(pivot, *i)) {
			std::iter_swap(i, gt--);
		} else {
			i++;
		}
	}
	return {lt, gt};
}

inline int log2_floor(size_t n) {
	int r = 0;
	while (n >>= 1) r++;
	return r;
}

// Small, fast, non-cryptographic PRNG used purely to jitter pivot samples / break
// adversarial patterns. Seeded once per process from clock + stack address entropy.
struct XorShift64 {
	uint64_t s;
	explicit XorShift64(uint64_t seed) : s(seed ? seed : 0x9E3779B97F4A7C15ULL) {}
	uint64_t next() {
		s ^= s << 13;
		s ^= s >> 7;
		s ^= s << 17;
		return s;
	}
	uint64_t bounded(uint64_t bound) { return bound ? next() % bound : 0; }
};

inline uint64_t entropy_seed() {
	auto t = std::chrono::high_resolution_clock::now().time_since_epoch().count();
	static thread_local int marker = 0;
	return static_cast<uint64_t>(t) ^ (reinterpret_cast<uintptr_t>(&marker) * 0x9E3779B97F4A7C15ULL);
}

// "Expensive to move" record type (32 bytes, exceeds blqs's 16-byte "cheap" cutoff),
// used to exercise the BlockQuicksort/index-permutation code path in addition to the
// branchless-buffer path that plain doubles take.
struct Record {
	int64_t key;
	char payload[24];
	bool operator<(const Record& other) const { return key < other.key; }
};

} // namespace bench
