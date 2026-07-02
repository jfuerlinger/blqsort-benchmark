// SPDX-License-Identifier: MIT
// pdq_qsort.h - compact reimplementation of the pattern-defeating quicksort
// strategy (Orson Peters, https://github.com/orlp/pdqsort, zlib license; the
// "basic" variant without the branchless block partition, since branchless
// partitioning is exactly what blqsort itself contributes). Optimizations:
//
//   - ninther pivot selection above a threshold, median-of-3 below
//   - already-partitioned detection: if a partition pass moved nothing, an
//     attempted "partial insertion sort" (bounded number of displaced slots)
//     finishes nearly-sorted partitions in O(n) instead of recursing further
//   - equal-elements shortcut: when the pivot equals the element just left of
//     the partition, everything equal to it is swept into place with a single
//     partition_left pass and skipped (few-unique inputs become near-linear)
//   - pattern breaking: a highly unbalanced partition triggers deterministic
//     element shuffles that destroy adversarial layouts before retrying
//   - bad-partition budget (log2 n) with heapsort fallback: O(n log n) worst case
//   - unguarded insertion sort for non-leftmost partitions (saves the bounds
//     check in the hottest small-array loop, the pivot acts as sentinel)
//
// Ranges are half-open [begin, end) as in the original pdqsort.
#pragma once

#include <cstddef>
#include <functional>
#include <utility>

#include "common.h"

namespace pdqs {

constexpr ptrdiff_t INSERTION_CUTOFF = 24;
constexpr ptrdiff_t NINTHER_MIN = 128;
constexpr ptrdiff_t PARTIAL_INSERTION_LIMIT = 8;

// Insertion sort variant that may read *(begin-1) as a sentinel; only legal for
// partitions that are not leftmost (there is always a smaller element before them).
template <typename T, typename Compare>
static inline void unguarded_insertion_sort(T* begin, T* end, Compare comp) {
	if (begin == end) return;
	for (T* cur = begin + 1; cur != end; ++cur) {
		T* sift = cur;
		T* sift_1 = cur - 1;
		if (comp(*sift, *sift_1)) {
			T tmp = std::move(*sift);
			do { *sift-- = std::move(*sift_1); } while (comp(tmp, *--sift_1));
			*sift = std::move(tmp);
		}
	}
}

// Bounded-effort insertion sort: gives up (returns false) once more than
// PARTIAL_INSERTION_LIMIT element slots have been displaced in total.
template <typename T, typename Compare>
static inline bool partial_insertion_sort(T* begin, T* end, Compare comp) {
	if (begin == end) return true;
	ptrdiff_t limit = 0;
	for (T* cur = begin + 1; cur != end; ++cur) {
		T* sift = cur;
		T* sift_1 = cur - 1;
		if (comp(*sift, *sift_1)) {
			T tmp = std::move(*sift);
			do { *sift-- = std::move(*sift_1); } while (sift != begin && comp(tmp, *--sift_1));
			*sift = std::move(tmp);
			limit += cur - sift;
		}
		if (limit > PARTIAL_INSERTION_LIMIT) return false;
	}
	return true;
}

// Hoare-style partition around the pivot at *begin. Returns the final pivot
// position and whether the pass found the range already partitioned.
// Precondition (established by the pivot selection): some element >= pivot
// exists to the right, so the forward scan needs no bounds check.
template <typename T, typename Compare>
static inline std::pair<T*, bool> partition_right(T* begin, T* end, Compare comp) {
	T pivot = std::move(*begin);
	T* first = begin;
	T* last = end;

	while (comp(*++first, pivot)) {}
	if (first - 1 == begin) while (first < last && !comp(*--last, pivot)) {}
	else                    while (!comp(*--last, pivot)) {}

	bool already_partitioned = first >= last;
	while (first < last) {
		std::iter_swap(first, last);
		while (comp(*++first, pivot)) {}
		while (!comp(*--last, pivot)) {}
	}
	T* pivot_pos = first - 1;
	*begin = std::move(*pivot_pos);
	*pivot_pos = std::move(pivot);
	return {pivot_pos, already_partitioned};
}

// Mirror image of partition_right that puts elements equal to the pivot into the
// left part; used to skip over runs of duplicates.
template <typename T, typename Compare>
static inline T* partition_left(T* begin, T* end, Compare comp) {
	T pivot = std::move(*begin);
	T* first = begin;
	T* last = end;

	while (comp(pivot, *--last)) {}
	if (last + 1 == end) while (first < last && !comp(pivot, *++first)) {}
	else                 while (!comp(pivot, *++first)) {}

	while (first < last) {
		std::iter_swap(first, last);
		while (comp(pivot, *--last)) {}
		while (!comp(pivot, *++first)) {}
	}
	T* pivot_pos = last;
	*begin = std::move(*pivot_pos);
	*pivot_pos = std::move(pivot);
	return pivot_pos;
}

template <typename T, typename Compare>
static void pdq_loop(T* begin, T* end, Compare comp, int bad_allowed, bool leftmost) {
	while (true) {
		ptrdiff_t size = end - begin;

		if (size < INSERTION_CUTOFF) {
			if (size > 1) {
				if (leftmost) bench::insertion_sort(begin, end - 1, comp);
				else unguarded_insertion_sort(begin, end, comp);
			}
			return;
		}

		ptrdiff_t s2 = size / 2;
		if (size > NINTHER_MIN) {
			bench::median3(begin, begin + s2, end - 1, comp);
			bench::median3(begin + 1, begin + (s2 - 1), end - 2, comp);
			bench::median3(begin + 2, begin + (s2 + 1), end - 3, comp);
			bench::median3(begin + (s2 - 1), begin + s2, begin + (s2 + 1), comp);
			std::iter_swap(begin, begin + s2);
		} else {
			bench::median3(begin + s2, begin, end - 1, comp);
		}

		// Not leftmost and the element before us equals the pivot: sweep the whole
		// run of duplicates into place and skip it.
		if (!leftmost && !comp(*(begin - 1), *begin)) {
			begin = partition_left(begin, end, comp) + 1;
			continue;
		}

		auto part = partition_right(begin, end, comp);
		T* pivot_pos = part.first;
		bool already_partitioned = part.second;

		ptrdiff_t l_size = pivot_pos - begin;
		ptrdiff_t r_size = end - (pivot_pos + 1);
		bool highly_unbalanced = l_size < size / 8 || r_size < size / 8;

		if (highly_unbalanced) {
			if (--bad_allowed == 0) {
				bench::heap_sort_fb(begin, end - 1, comp);
				return;
			}
			// Break suspected adversarial patterns with a few deterministic swaps.
			if (l_size >= INSERTION_CUTOFF) {
				std::iter_swap(begin, begin + l_size / 4);
				std::iter_swap(pivot_pos - 1, pivot_pos - l_size / 4);
				if (l_size > NINTHER_MIN) {
					std::iter_swap(begin + 1, begin + (l_size / 4 + 1));
					std::iter_swap(begin + 2, begin + (l_size / 4 + 2));
					std::iter_swap(pivot_pos - 2, pivot_pos - (l_size / 4 + 1));
					std::iter_swap(pivot_pos - 3, pivot_pos - (l_size / 4 + 2));
				}
			}
			if (r_size >= INSERTION_CUTOFF) {
				std::iter_swap(pivot_pos + 1, pivot_pos + (1 + r_size / 4));
				std::iter_swap(end - 1, end - r_size / 4);
				if (r_size > NINTHER_MIN) {
					std::iter_swap(pivot_pos + 2, pivot_pos + (2 + r_size / 4));
					std::iter_swap(pivot_pos + 3, pivot_pos + (3 + r_size / 4));
					std::iter_swap(end - 2, end - (1 + r_size / 4));
					std::iter_swap(end - 3, end - (2 + r_size / 4));
				}
			}
		} else if (already_partitioned &&
					partial_insertion_sort(begin, pivot_pos, comp) &&
					partial_insertion_sort(pivot_pos + 1, end, comp)) {
			return;
		}

		pdq_loop(begin, pivot_pos, comp, bad_allowed, leftmost);
		begin = pivot_pos + 1;
		leftmost = false;
	}
}

template <typename T, typename Compare = std::less<T>>
void sort(T* first, T* last, Compare comp = Compare()) {
	if (last - first < 2) return;
	pdq_loop(first, last, comp, bench::log2_floor(static_cast<size_t>(last - first)), true);
}

} // namespace pdqs
