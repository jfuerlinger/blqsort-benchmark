#!/usr/bin/env node
// run_benchmarks.mjs - drives the full benchmark matrix. Each configuration is
// executed in a fresh ./native/build/bench process (honest peak-RSS attribution),
// results are collected into results/results.json and dashboard/data.js.
//
//   node scripts/run_benchmarks.mjs            full sweep
//   node scripts/run_benchmarks.mjs --quick    reduced sweep for smoke testing
import { execFileSync, execSync } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { cpus, totalmem, platform, release, arch } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..");
const BENCH = join(ROOT, "native", "build", "bench");
const QUICK = process.argv.includes("--quick");

const ALGOS = ["std_sort", "blqs", "blqs_mt", "blqs_plus", "dual_pivot", "three_way", "pdq", "par_qs"];
const ALGO_LABELS = {
  std_sort: "std::sort (Referenz)",
  blqs: "blqsort (Original)",
  blqs_mt: "blqsort MT (Original)",
  blqs_plus: "blqs+ (optimiert)",
  dual_pivot: "Dual-Pivot (Yaroslavskiy)",
  three_way: "3-Wege (Dutch Flag)",
  pdq: "PDQ (pattern-defeating)",
  par_qs: "Parallel (Fork-Join)",
};
const DISTS = ["random", "ascending", "descending", "nearly_sorted", "few_unique", "all_equal", "organ_pipe"];

const SIZE_SWEEP_SIZES = QUICK ? [10_000, 1_000_000] : [10_000, 100_000, 1_000_000, 10_000_000];
const SIZE_SWEEP_TYPES = ["double", "int32", "record"];
const DIST_SWEEP_SIZE = 1_000_000;
const DIST_SWEEP_TYPES = ["double", "record"];

function trialsFor(n) {
  return n >= 10_000_000 ? 3 : 5;
}

// Build the configuration list; keys dedupe the overlap between the two sweeps.
const configs = new Map();
for (const type of SIZE_SWEEP_TYPES)
  for (const n of SIZE_SWEEP_SIZES)
    for (const algo of ALGOS)
      configs.set(`${algo}|${type}|random|${n}`, { algo, type, dist: "random", n });
for (const type of DIST_SWEEP_TYPES)
  for (const dist of QUICK ? ["random", "few_unique", "descending"] : DISTS)
    for (const algo of ALGOS)
      configs.set(`${algo}|${type}|${dist}|${DIST_SWEEP_SIZE}`, { algo, type, dist, n: DIST_SWEEP_SIZE });

function hostMeta() {
  let cpuBrand = cpus()[0]?.model ?? "unknown";
  let compiler = "unknown";
  try { compiler = execSync("clang++ --version | head -1").toString().trim(); } catch {}
  if (platform() === "darwin") {
    try { cpuBrand = execSync("sysctl -n machdep.cpu.brand_string").toString().trim(); } catch {}
  }
  return {
    date: new Date().toISOString(),
    platform: `${platform()} ${release()} (${arch()})`,
    cpu: cpuBrand,
    cores: cpus().length,
    memory_gb: Math.round(totalmem() / 1024 ** 3),
    compiler,
    flags: "-std=c++17 -O3",
    algo_labels: ALGO_LABELS,
  };
}

const results = [];
const list = [...configs.values()];
const t0 = Date.now();
let failed = 0;

for (let i = 0; i < list.length; i++) {
  const { algo, type, dist, n } = list[i];
  const args = [
    "--algo", algo, "--type", type, "--dist", dist,
    "--size", String(n), "--trials", String(trialsFor(n)),
    "--count-comparisons",
  ];
  process.stderr.write(`[${String(i + 1).padStart(3)}/${list.length}] ${algo} ${type} ${dist} n=${n} ... `);
  try {
    const out = execFileSync(BENCH, args, { encoding: "utf8", timeout: 300_000 });
    const rec = JSON.parse(out.trim());
    if (!rec.verified) throw new Error("verification failed");
    results.push(rec);
    process.stderr.write(`${rec.wall_median.toFixed(4)}s\n`);
  } catch (err) {
    failed++;
    process.stderr.write(`FEHLER: ${err.message}\n`);
  }
}

const data = { meta: hostMeta(), results };
mkdirSync(join(ROOT, "results"), { recursive: true });
writeFileSync(join(ROOT, "results", "results.json"), JSON.stringify(data, null, 1));
writeFileSync(
  join(ROOT, "dashboard", "data.js"),
  "// Auto-generiert von scripts/run_benchmarks.mjs - nicht von Hand editieren.\n" +
    `window.BENCH_DATA = ${JSON.stringify(data)};\n`
);

process.stderr.write(
  `\nfertig: ${results.length} Konfigurationen in ${((Date.now() - t0) / 60000).toFixed(1)} min` +
    (failed ? `, ${failed} FEHLGESCHLAGEN\n` : "\n")
);
process.exit(failed ? 1 : 0);
