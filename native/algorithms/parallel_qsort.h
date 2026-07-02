// SPDX-License-Identifier: MIT
// parallel_qsort.h - fork-join parallel quicksort on top of the blqs_plus core.
//
// Lesson baked into this design (measured on Apple M4): the top-level split runs
// sequentially before any thread can start, so by Amdahl's law its per-element
// cost caps the whole speedup. A first version used a branchy Dutch-flag
// partition for the splits and gained NOTHING over the sequential sort - the
// split pass alone cost as much as blqs_plus needs for the entire array.
// Optimizations:
//
//   - top-level splits reuse blqs_plus::partition_large, the same branchless
//     buffer partition the sequential core uses, keeping the sequential prefix
//     cheap (for trivially copyable types; other types fall back to a Dutch-flag
//     3-way split, where duplicates at least never reach a worker thread)
//   - structured fork-join (spawn one side, recurse the other, join): thread
//     count bounded by the budget, every thread joined, no globals - unlike the
//     original blqs_thr.h, which coordinates detached threads via a global
//     atomic counter and condition variable
//   - budget halving bounds parallel recursion depth at O(log #threads);
//     below that (or below the grain size) the sequential algorithm runs with
//     its own worst-case guarantees
#pragma once

#include <cstddef>
#include <functional>
#include <thread>
#include <type_traits>
#include <utility>

#include "blqs_plus.h"
#include "common.h"

namespace parqs {

constexpr ptrdiff_t GRAIN = 1 << 16; // 65536 elements

template <typename T, typename Compare>
static void par_rec(T* left, T* right, Compare comp, int budget) {
	if (right - left < 1) return;
	if (right - left + 1 <= GRAIN || budget <= 1) {
		blqs_plus::sort(left, right + 1, comp);
		return;
	}

	T* split_lo; // spawn [left, split_lo], continue (split_hi, right]
	T* split_hi;
	if constexpr (std::is_trivially_copyable_v<T>) {
		T* mid = blqs_plus::partition_large(left, right, comp);
		split_lo = mid - 1;
		split_hi = mid;
	} else {
		T* mid = left + (right - left) / 2;
		ptrdiff_t n8 = (right - left) / 8;
		bench::median3(left, left + n8, left + 2 * n8, comp);
		bench::median3(mid - n8, mid, mid + n8, comp);
		bench::median3(right - 2 * n8, right - n8, right, comp);
		bench::median3(left + n8, mid, right - n8, comp);
		auto pr = bench::partition_three_way(left, right, *mid, comp);
		split_lo = pr.first - 1;
		split_hi = pr.second;
	}

	int half = budget / 2;
	std::thread worker([=] { par_rec(left, split_lo, comp, half); });
	par_rec(split_hi + 1, right, comp, budget - half);
	worker.join();
}

template <typename T, typename Compare = std::less<T>>
void sort(T* first, T* last, Compare comp = Compare()) {
	if (last - first < 2) return;
	unsigned hw = std::thread::hardware_concurrency();
	par_rec(first, last - 1, comp, hw > 0 ? static_cast<int>(hw) : 4);
}

} // namespace parqs
