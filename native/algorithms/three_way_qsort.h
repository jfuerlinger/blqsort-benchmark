// SPDX-License-Identifier: MIT
// three_way_qsort.h - single-pivot quicksort built around Dijkstra's Dutch-flag
// 3-way partition (the Bentley-McIlroy "fat pivot" idea). Optimizations:
//
//   - every partition pass groups ALL elements equal to the pivot in the middle
//     and never touches them again: duplicate-heavy input becomes O(n * #unique)
//   - ninther (median of 3 medians of 3) pivot selection for larger partitions,
//     plain median-of-3 for smaller ones
//   - tail-call elimination: recurse into the smaller side, loop on the larger,
//     bounding stack depth at O(log n)
//   - insertion sort below a small-n cutoff
//   - introsort-style depth budget with heapsort fallback for a guaranteed
//     O(n log n) worst case
#pragma once

#include <cstddef>
#include <functional>
#include <utility>

#include "common.h"

namespace twqs {

constexpr ptrdiff_t CUTOFF = 32;
constexpr ptrdiff_t NINTHER_MIN = 128;

template <typename T, typename Compare>
static void tw_loop(T* left, T* right, Compare comp, int depth) {
	while (right - left >= CUTOFF) {
		if (depth-- <= 0) {
			bench::heap_sort_fb(left, right, comp);
			return;
		}
		T* mid = left + (right - left) / 2;
		if (right - left > NINTHER_MIN) {
			ptrdiff_t n8 = (right - left) / 8;
			bench::median3(left, left + n8, left + 2 * n8, comp);
			bench::median3(mid - n8, mid, mid + n8, comp);
			bench::median3(right - 2 * n8, right - n8, right, comp);
			bench::median3(left + n8, mid, right - n8, comp); // ninther lands on *mid
		} else {
			bench::median3(left, mid, right, comp);
		}

		auto pr = bench::partition_three_way(left, right, *mid, comp);
		T* lt = pr.first;
		T* gt = pr.second;

		if (lt - left < right - gt) {
			if (lt > left) tw_loop(left, lt - 1, comp, depth);
			if (gt >= right) return;
			left = gt + 1;
		} else {
			if (gt < right) tw_loop(gt + 1, right, comp, depth);
			if (lt <= left) return;
			right = lt - 1;
		}
	}
	bench::insertion_sort(left, right, comp);
}

template <typename T, typename Compare = std::less<T>>
void sort(T* first, T* last, Compare comp = Compare()) {
	if (last - first < 2) return;
	tw_loop(first, last - 1, comp, 2 * bench::log2_floor(static_cast<size_t>(last - first)));
}

} // namespace twqs
