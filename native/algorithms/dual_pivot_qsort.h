// SPDX-License-Identifier: MIT
// dual_pivot_qsort.h - Yaroslavskiy dual-pivot quicksort (the scheme behind
// Java's Arrays.sort for primitives) with the usual production hardening:
//
//   - two pivots chosen from a fully sorted 5-element sample, splitting each
//     partition into three parts (< P1, P1..P2, > P2) per pass, which reduces
//     total element moves versus classic single-pivot Hoare partitioning
//   - equal-pivot detection: when both sample pivots compare equal the input is
//     duplicate-heavy at that value, so a Dutch-flag 3-way pass removes the
//     whole equal region in one go instead of degenerating
//   - insertion sort below a small-n cutoff
//   - introsort-style depth budget (2*log2 n) with heapsort fallback, so the
//     worst case stays O(n log n) even on adversarial input
#pragma once

#include <cstddef>
#include <functional>
#include <utility>

#include "common.h"

namespace dpqs {

constexpr ptrdiff_t CUTOFF = 32;

template <typename T, typename Compare>
static void dp_loop(T* left, T* right, Compare comp, int depth) {
	while (right - left >= CUTOFF) {
		if (depth-- <= 0) {
			bench::heap_sort_fb(left, right, comp);
			return;
		}
		ptrdiff_t n = right - left + 1;
		ptrdiff_t s = n / 6;

		// Fully sort a spread-out 5-element sample; 2nd and 4th become the pivots.
		T* p1 = left + s;
		T* p2 = left + 2 * s;
		T* p3 = left + n / 2;
		T* p4 = right - 2 * s;
		T* p5 = right - s;
		auto s2 = [&](T* a, T* b) { if (comp(*b, *a)) std::iter_swap(a, b); };
		s2(p1, p2); s2(p4, p5); s2(p1, p3); s2(p2, p3); s2(p1, p4);
		s2(p3, p4); s2(p2, p5); s2(p2, p3); s2(p4, p5);

		if (!comp(*p2, *p4)) {
			// Sample pivots equal -> duplicate-heavy input; one 3-way pass
			// removes the entire equal region.
			auto pr = bench::partition_three_way(left, right, *p2, comp);
			T* lt = pr.first;
			T* gt = pr.second;
			if (lt - left < right - gt) {
				if (lt > left) dp_loop(left, lt - 1, comp, depth);
				if (gt >= right) return;
				left = gt + 1;
			} else {
				if (gt < right) dp_loop(gt + 1, right, comp, depth);
				if (lt <= left) return;
				right = lt - 1;
			}
			continue;
		}

		std::iter_swap(left, p2);
		std::iter_swap(right, p4);
		T piv1 = *left;
		T piv2 = *right;

		// Yaroslavskiy partition into  < piv1 | piv1..piv2 | > piv2.
		T* less = left + 1;
		T* great = right - 1;
		for (T* k = less; k <= great; k++) {
			if (comp(*k, piv1)) {
				std::iter_swap(k, less++);
			} else if (comp(piv2, *k)) {
				while (k < great && comp(piv2, *great)) great--;
				std::iter_swap(k, great--);
				if (comp(*k, piv1)) std::iter_swap(k, less++);
			}
		}
		std::iter_swap(left, less - 1);
		std::iter_swap(right, great + 1);

		// Recurse on the two outer parts, iterate on the middle one.
		if (less - 2 > left) dp_loop(left, less - 2, comp, depth);
		if (great + 2 < right) dp_loop(great + 2, right, comp, depth);
		left = less;
		right = great;
	}
	bench::insertion_sort(left, right, comp);
}

template <typename T, typename Compare = std::less<T>>
void sort(T* first, T* last, Compare comp = Compare()) {
	if (last - first < 2) return;
	dp_loop(first, last - 1, comp, 2 * bench::log2_floor(static_cast<size_t>(last - first)));
}

} // namespace dpqs
