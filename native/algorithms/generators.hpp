// SPDX-License-Identifier: MIT
// generators.hpp - input distributions for the sorting benchmark.
// Chosen to stress the specific optimizations under test: presortedness
// detection (ascending/descending/nearly_sorted), duplicate handling
// (few_unique/all_equal) and classic median-of-3 killers (organ_pipe).
#pragma once

#include <algorithm>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace bench {

enum class Dist { Random, Ascending, Descending, NearlySorted, FewUnique, AllEqual, OrganPipe };

inline Dist parse_dist(const std::string& s) {
	if (s == "random") return Dist::Random;
	if (s == "ascending") return Dist::Ascending;
	if (s == "descending") return Dist::Descending;
	if (s == "nearly_sorted") return Dist::NearlySorted;
	if (s == "few_unique") return Dist::FewUnique;
	if (s == "all_equal") return Dist::AllEqual;
	if (s == "organ_pipe") return Dist::OrganPipe;
	throw std::invalid_argument("unknown distribution: " + s);
}

inline const char* dist_name(Dist d) {
	switch (d) {
	case Dist::Random: return "random";
	case Dist::Ascending: return "ascending";
	case Dist::Descending: return "descending";
	case Dist::NearlySorted: return "nearly_sorted";
	case Dist::FewUnique: return "few_unique";
	case Dist::AllEqual: return "all_equal";
	case Dist::OrganPipe: return "organ_pipe";
	}
	return "?";
}

inline const std::vector<Dist>& all_dists() {
	static const std::vector<Dist> d = {Dist::Random,  Dist::Ascending,   Dist::Descending, Dist::NearlySorted,
										 Dist::FewUnique, Dist::AllEqual,  Dist::OrganPipe};
	return d;
}

// Generates integer keys; callers map these onto the benchmarked element type.
inline std::vector<int64_t> generate_keys(Dist d, size_t n, uint64_t seed) {
	std::vector<int64_t> v(n);
	std::mt19937_64 rng(seed);
	switch (d) {
	case Dist::Random: {
		std::uniform_int_distribution<int64_t> dist(0, static_cast<int64_t>(n) * 4 + 1);
		for (size_t i = 0; i < n; i++) v[i] = dist(rng);
		break;
	}
	case Dist::Ascending:
		for (size_t i = 0; i < n; i++) v[i] = static_cast<int64_t>(i);
		break;
	case Dist::Descending:
		for (size_t i = 0; i < n; i++) v[i] = static_cast<int64_t>(n - i);
		break;
	case Dist::NearlySorted: {
		for (size_t i = 0; i < n; i++) v[i] = static_cast<int64_t>(i);
		if (n > 1) {
			size_t swaps = std::max<size_t>(1, n / 100); // ~1% of positions perturbed
			std::uniform_int_distribution<size_t> idx(0, n - 1);
			for (size_t k = 0; k < swaps; k++) std::swap(v[idx(rng)], v[idx(rng)]);
		}
		break;
	}
	case Dist::FewUnique: {
		const int64_t K = 8; // small, fixed cardinality regardless of n
		std::uniform_int_distribution<int64_t> dist(0, K - 1);
		for (size_t i = 0; i < n; i++) v[i] = dist(rng);
		break;
	}
	case Dist::AllEqual:
		std::fill(v.begin(), v.end(), int64_t(42));
		break;
	case Dist::OrganPipe: {
		size_t half = n / 2;
		for (size_t i = 0; i < n; i++) v[i] = static_cast<int64_t>(i <= half ? i : (n - i));
		break;
	}
	}
	return v;
}

} // namespace bench
