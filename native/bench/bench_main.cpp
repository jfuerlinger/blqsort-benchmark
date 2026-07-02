// SPDX-License-Identifier: MIT
// bench_main.cpp - benchmark harness. One process run measures exactly one
// (algorithm, element type, distribution, size) configuration and prints a
// single JSON object to stdout. Running each configuration in a fresh process
// keeps peak-RSS attribution and caches honest between algorithms; the sweep
// across the whole matrix is orchestrated by scripts/run_benchmarks.mjs.
//
// Measured per configuration:
//   - wall_s[]  wall-clock seconds per trial (sorting only; the data reset
//               between trials is untimed)
//   - cpu_s[]   process CPU seconds per trial (user+sys; > wall on the
//               multi-threaded algorithms, which shows parallel efficiency)
//   - mem_delta_bytes  peak-RSS growth caused by sorting (data arrays are
//               allocated and touched before the baseline is taken)
//   - comparisons  comparator invocations from one extra untimed pass
//   - verified  output of the last trial is sorted AND is a permutation of the
//               input (checked against an independently sorted key array)
#include <algorithm>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../algorithms/common.h"
#include "../algorithms/generators.hpp"
#include "iface.h"

using bench::Record;

template <typename T> T from_key(int64_t k);
template <> double from_key<double>(int64_t k) { return static_cast<double>(k); }
template <> int32_t from_key<int32_t>(int64_t k) { return static_cast<int32_t>(k); }
template <> Record from_key<Record>(int64_t k) {
	Record r;
	r.key = k;
	std::memset(r.payload, 0xAB, sizeof r.payload);
	return r;
}

inline int64_t key_of(double v) { return static_cast<int64_t>(v); }
inline int64_t key_of(int32_t v) { return v; }
inline int64_t key_of(const Record& r) { return r.key; }

struct Options {
	std::string algo = "std_sort";
	std::string type = "double";
	std::string dist = "random";
	size_t n = 1000000;
	int trials = 5;
	bool count_comparisons = false;
};

static double median_of(std::vector<double> v) {
	std::sort(v.begin(), v.end());
	size_t m = v.size() / 2;
	return v.size() % 2 ? v[m] : (v[m - 1] + v[m]) / 2.0;
}

template <typename T>
static int run_config(const Options& opt) {
	uint64_t seed = 0xC0FFEEULL ^ (opt.n * 0x9E3779B97F4A7C15ULL) ^
					std::hash<std::string>{}(opt.dist);
	std::vector<int64_t> keys = bench::generate_keys(bench::parse_dist(opt.dist), opt.n, seed);

	std::vector<T> master(opt.n);
	for (size_t i = 0; i < opt.n; i++) master[i] = from_key<T>(keys[i]);
	std::vector<T> work = master; // allocates AND touches every page

	std::vector<int64_t> ref_keys = keys;
	std::sort(ref_keys.begin(), ref_keys.end());

	uint64_t rss_before = bench::peak_rss_bytes();

	std::vector<double> wall(opt.trials), cpu(opt.trials);
	for (int t = 0; t < opt.trials; t++) {
		std::copy(master.begin(), master.end(), work.begin());
		double cpu0 = bench::cpu_time_s();
		bench::Timer timer;
		run_sort(opt.algo, work.data(), work.data() + opt.n);
		wall[t] = timer.elapsed_s();
		cpu[t] = bench::cpu_time_s() - cpu0;
	}

	uint64_t rss_after = bench::peak_rss_bytes();

	bool verified = true;
	for (size_t i = 0; i < opt.n; i++) {
		if (key_of(work[i]) != ref_keys[i]) { verified = false; break; }
	}

	int64_t comparisons = -1;
	if (opt.count_comparisons) {
		std::copy(master.begin(), master.end(), work.begin());
		comparisons = static_cast<int64_t>(run_sort_counted(opt.algo, work.data(), work.data() + opt.n));
		for (size_t i = 0; i < opt.n; i++) {
			if (key_of(work[i]) != ref_keys[i]) { verified = false; break; }
		}
	}

	double wmin = *std::min_element(wall.begin(), wall.end());
	double wmed = median_of(wall);
	double cmed = median_of(cpu);

	printf("{\"algo\":\"%s\",\"type\":\"%s\",\"dist\":\"%s\",\"n\":%zu,\"trials\":%d,", opt.algo.c_str(),
		   opt.type.c_str(), opt.dist.c_str(), opt.n, opt.trials);
	printf("\"wall_s\":[");
	for (int t = 0; t < opt.trials; t++) printf("%s%.6f", t ? "," : "", wall[t]);
	printf("],\"cpu_s\":[");
	for (int t = 0; t < opt.trials; t++) printf("%s%.6f", t ? "," : "", cpu[t]);
	printf("],\"wall_min\":%.6f,\"wall_median\":%.6f,\"cpu_median\":%.6f,", wmin, wmed, cmed);
	printf("\"mem_delta_bytes\":%" PRIu64 ",\"peak_rss_bytes\":%" PRIu64 ",", rss_after - rss_before,
		   rss_after);
	printf("\"comparisons\":%lld,\"verified\":%s}\n", static_cast<long long>(comparisons),
		   verified ? "true" : "false");

	return verified ? 0 : 2;
}

int main(int argc, char** argv) {
	Options opt;
	for (int i = 1; i < argc; i++) {
		std::string a = argv[i];
		auto next = [&]() -> std::string {
			if (i + 1 >= argc) { fprintf(stderr, "missing value for %s\n", a.c_str()); exit(64); }
			return argv[++i];
		};
		if (a == "--algo") opt.algo = next();
		else if (a == "--type") opt.type = next();
		else if (a == "--dist") opt.dist = next();
		else if (a == "--size") opt.n = std::stoull(next());
		else if (a == "--trials") opt.trials = std::stoi(next());
		else if (a == "--count-comparisons") opt.count_comparisons = true;
		else if (a == "--list-algos") {
			for (const auto& info : all_algos())
				printf("%s\t%s\t%s\n", info.name, info.label, info.multithreaded ? "mt" : "st");
			return 0;
		}
		else {
			fprintf(stderr,
					"usage: bench --algo A --type double|int32|record --dist D --size N"
					" [--trials K] [--count-comparisons] [--list-algos]\n");
			return 64;
		}
	}
	if (opt.type == "double") return run_config<double>(opt);
	if (opt.type == "int32") return run_config<int32_t>(opt);
	if (opt.type == "record") return run_config<Record>(opt);
	fprintf(stderr, "unknown type: %s\n", opt.type.c_str());
	return 64;
}
