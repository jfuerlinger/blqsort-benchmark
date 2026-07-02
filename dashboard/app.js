// Sortier-Benchmark Dashboard - liest window.BENCH_DATA (data.js) und rendert
// alle Charts mit Chart.js (lokal in vendor/, komplett offline nutzbar).
"use strict";

const DATA = window.BENCH_DATA;
const R = DATA.results;
const META = DATA.meta;

const ALGO_ORDER = ["std_sort", "blqs", "blqs_mt", "blqs_plus", "dual_pivot", "three_way", "pdq", "par_qs"];
const COLORS = {
	std_sort: "#8f9bb0",
	blqs: "#5b9dff",
	blqs_mt: "#2e6fd8",
	blqs_plus: "#3fce8a",
	dual_pivot: "#ffb84d",
	three_way: "#c792ea",
	pdq: "#ff6b7a",
	par_qs: "#4dd6d2",
};
const DIST_LABELS = {
	random: "Zufällig",
	ascending: "Aufsteigend",
	descending: "Absteigend",
	nearly_sorted: "Fast sortiert",
	few_unique: "Wenige Werte",
	all_equal: "Alle gleich",
	organ_pipe: "Orgelpfeife",
};
const TYPE_LABELS = { double: "double (8 B)", int32: "int32 (4 B)", record: "Struct (32 B)" };

const state = {
	type: "double",
	enabled: new Set(ALGO_ORDER),
};

const label = (a) => META.algo_labels?.[a] ?? a;
const q = (sel) => document.querySelector(sel);

function rows(filter) {
	return R.filter((r) =>
		Object.entries(filter).every(([k, v]) => r[k] === v) && state.enabled.has(r.algo)
	);
}
function activeAlgos() {
	return ALGO_ORDER.filter((a) => state.enabled.has(a));
}
function fmtTime(s) {
	if (s >= 1) return s.toFixed(2) + " s";
	if (s >= 1e-3) return (s * 1e3).toPrecision(3) + " ms";
	return (s * 1e6).toFixed(0) + " µs";
}
function fmtBytes(b) {
	if (b >= 1024 ** 3) return (b / 1024 ** 3).toFixed(2) + " GiB";
	if (b >= 1024 ** 2) return (b / 1024 ** 2).toFixed(1) + " MiB";
	if (b >= 1024) return (b / 1024).toFixed(0) + " KiB";
	return b + " B";
}
function fmtCount(c) {
	if (c >= 1e9) return (c / 1e9).toFixed(2) + " Mrd";
	if (c >= 1e6) return (c / 1e6).toFixed(1) + " Mio";
	if (c >= 1e3) return (c / 1e3).toFixed(0) + " Tsd";
	return String(c);
}

Chart.defaults.color = "#93a0b8";
Chart.defaults.borderColor = "#2a3550";
Chart.defaults.font.family = getComputedStyle(document.body).fontFamily;
Chart.defaults.animation = false;
Chart.defaults.plugins.tooltip.backgroundColor = "#0c1220ee";
Chart.defaults.plugins.tooltip.borderColor = "#2a3550";
Chart.defaults.plugins.tooltip.borderWidth = 1;

const charts = {};
function makeChart(id, cfg) {
	charts[id]?.destroy();
	charts[id] = new Chart(q("#" + id), cfg);
}

// ---- Meta-Leiste ----
function renderMeta() {
	q("#meta").innerHTML = `
		<span><b>${META.cpu}</b> · ${META.cores} Kerne · ${META.memory_gb} GB RAM</span>
		<span>${META.platform}</span>
		<span>${META.compiler} <b>${META.flags}</b></span>
		<span>Stand: <b>${new Date(META.date).toLocaleString("de-AT")}</b></span>`;
}

// ---- Steuerleiste ----
function renderControls() {
	const typeSeg = q("#type-seg");
	typeSeg.innerHTML = "";
	for (const t of ["double", "int32", "record"]) {
		const b = document.createElement("button");
		b.textContent = TYPE_LABELS[t];
		b.classList.toggle("active", state.type === t);
		b.onclick = () => { state.type = t; renderAll(); };
		typeSeg.appendChild(b);
	}
	const at = q("#algo-toggles");
	at.innerHTML = "";
	for (const a of ALGO_ORDER) {
		const b = document.createElement("button");
		b.classList.toggle("off", !state.enabled.has(a));
		b.innerHTML = `<span class="dot" style="background:${COLORS[a]}"></span>${label(a)}`;
		b.onclick = () => {
			if (state.enabled.has(a)) { if (state.enabled.size > 1) state.enabled.delete(a); }
			else state.enabled.add(a);
			renderAll();
		};
		at.appendChild(b);
	}
}

// ---- 1: Speedup vs std::sort (Hero) ----
function renderSpeedup() {
	const sizes = [...new Set(R.filter((r) => r.dist === "random" && r.type === state.type).map((r) => r.n))];
	const n = Math.max(...sizes);
	const base = R.find((r) => r.algo === "std_sort" && r.type === state.type && r.dist === "random" && r.n === n);
	const algos = activeAlgos().filter((a) => a !== "std_sort");
	const vals = algos.map((a) => {
		const rec = R.find((r) => r.algo === a && r.type === state.type && r.dist === "random" && r.n === n);
		return rec && base ? base.wall_median / rec.wall_median : null;
	});
	q("#speedup-desc").textContent =
		`Median-Laufzeit von std::sort geteilt durch Median-Laufzeit des Algorithmus - ` +
		`zufällige Daten, n = ${n.toLocaleString("de-AT")}, Typ ${TYPE_LABELS[state.type]}. Größer ist besser; 1,0 = gleich schnell wie std::sort.`;
	makeChart("chart-speedup", {
		type: "bar",
		data: {
			labels: algos.map(label),
			datasets: [{
				data: vals,
				backgroundColor: algos.map((a) => COLORS[a]),
				borderRadius: 6,
			}],
		},
		options: {
			indexAxis: "y",
			maintainAspectRatio: false,
			scales: {
				x: { title: { display: true, text: "Speedup-Faktor (×)" }, beginAtZero: true, grid: { color: "#22304a" } },
				y: { grid: { display: false } },
			},
			plugins: {
				legend: { display: false },
				tooltip: { callbacks: { label: (c) => ` ${c.parsed.x.toFixed(2)}× schneller als std::sort` } },
				annotationLine: {},
			},
		},
		plugins: [{
			id: "annotationLine",
			afterDraw(chart) {
				const xs = chart.scales.x;
				const x = xs.getPixelForValue(1);
				const { top, bottom } = chart.chartArea;
				const ctx = chart.ctx;
				ctx.save();
				ctx.strokeStyle = "#8f9bb0";
				ctx.setLineDash([5, 4]);
				ctx.beginPath(); ctx.moveTo(x, top); ctx.lineTo(x, bottom); ctx.stroke();
				ctx.fillStyle = "#8f9bb0";
				ctx.font = "11px sans-serif";
				ctx.fillText("std::sort", x + 5, top + 12);
				ctx.restore();
			},
		}],
	});
}

// ---- 2: Laufzeit vs. Größe (log-log) ----
function renderScaling() {
	const sizes = [...new Set(R.filter((r) => r.dist === "random" && r.type === state.type).map((r) => r.n))].sort((a, b) => a - b);
	const datasets = activeAlgos().map((a) => ({
		label: label(a),
		data: sizes.map((n) => {
			const rec = R.find((r) => r.algo === a && r.type === state.type && r.dist === "random" && r.n === n);
			return rec ? { x: n, y: rec.wall_median } : null;
		}).filter(Boolean),
		borderColor: COLORS[a],
		backgroundColor: COLORS[a],
		tension: 0.25,
		pointRadius: 4,
		borderWidth: 2.4,
	}));
	makeChart("chart-scaling", {
		type: "line",
		data: { datasets },
		options: {
			maintainAspectRatio: false,
			scales: {
				x: {
					type: "logarithmic", title: { display: true, text: "Anzahl Elemente n" },
					ticks: { callback: (v) => Number(v).toLocaleString("de-AT") }, grid: { color: "#22304a" },
				},
				y: {
					type: "logarithmic", title: { display: true, text: "Median-Laufzeit" },
					ticks: { callback: (v) => fmtTime(Number(v)) }, grid: { color: "#22304a" },
				},
			},
			plugins: {
				tooltip: { callbacks: { label: (c) => ` ${c.dataset.label}: ${fmtTime(c.parsed.y)}` } },
			},
		},
	});
}

// ---- 3: Durchsatz (Elemente/s) vs. Größe ----
function renderThroughput() {
	const sizes = [...new Set(R.filter((r) => r.dist === "random" && r.type === state.type).map((r) => r.n))].sort((a, b) => a - b);
	const datasets = activeAlgos().map((a) => ({
		label: label(a),
		data: sizes.map((n) => {
			const rec = R.find((r) => r.algo === a && r.type === state.type && r.dist === "random" && r.n === n);
			return rec ? { x: n, y: n / rec.wall_median / 1e6 } : null;
		}).filter(Boolean),
		borderColor: COLORS[a],
		backgroundColor: COLORS[a],
		tension: 0.25,
		pointRadius: 4,
		borderWidth: 2.4,
	}));
	makeChart("chart-throughput", {
		type: "line",
		data: { datasets },
		options: {
			maintainAspectRatio: false,
			scales: {
				x: { type: "logarithmic", title: { display: true, text: "Anzahl Elemente n" },
					ticks: { callback: (v) => Number(v).toLocaleString("de-AT") }, grid: { color: "#22304a" } },
				y: { title: { display: true, text: "Mio. Elemente / s" }, grid: { color: "#22304a" } },
			},
			plugins: { tooltip: { callbacks: { label: (c) => ` ${c.dataset.label}: ${c.parsed.y.toFixed(1)} Mio/s` } } },
		},
	});
}

// ---- 4: Verteilungs-Heatmap (relative Laufzeit) ----
function renderHeatmap() {
	const type = state.type === "int32" ? "double" : state.type; // Verteilungs-Sweep gibt es für double & record
	const dists = Object.keys(DIST_LABELS);
	const algos = activeAlgos();
	const n = 1000000;

	// Bestwert je Verteilung als Referenz (=1.0)
	const best = {};
	for (const d of dists) {
		const vals = algos
			.map((a) => R.find((r) => r.algo === a && r.type === type && r.dist === d && r.n === n))
			.filter(Boolean).map((r) => r.wall_median);
		best[d] = Math.min(...vals);
	}
	const colorFor = (ratio) => {
		// 1.0 -> grün, 3x -> gelb, >=9x -> rot (log-Skala)
		const t = Math.min(1, Math.log(ratio) / Math.log(9));
		const hue = 145 - 145 * t;
		return `hsl(${hue} 75% 62%)`;
	};
	let html = `<table><thead><tr><th style="text-align:left">Algorithmus</th>`;
	for (const d of dists) html += `<th>${DIST_LABELS[d]}</th>`;
	html += `</tr></thead><tbody>`;
	for (const a of algos) {
		html += `<tr><td class="name"><span class="dot" style="display:inline-block;width:9px;height:9px;border-radius:50%;background:${COLORS[a]};margin-right:7px"></span>${label(a)}</td>`;
		for (const d of dists) {
			const rec = R.find((r) => r.algo === a && r.type === type && r.dist === d && r.n === n);
			if (!rec) { html += `<td>-</td>`; continue; }
			const ratio = rec.wall_median / best[d];
			html += `<td class="val" style="background:${colorFor(ratio)}" title="${label(a)} · ${DIST_LABELS[d]}: ${fmtTime(rec.wall_median)} (${ratio.toFixed(2)}× vom Besten)">${fmtTime(rec.wall_median)}</td>`;
		}
		html += `</tr>`;
	}
	html += `</tbody></table>`;
	q("#heatmap").innerHTML = html;
	q("#heatmap-desc").textContent =
		`Median-Laufzeit bei n = 1.000.000, Typ ${TYPE_LABELS[type]}. Farbe = Abstand zum besten Algorithmus der Spalte ` +
		`(grün = Bester, rot = deutlich langsamer). So sieht man sofort, welche Optimierung auf welches Datenmuster zielt.` +
		(state.type === "int32" ? " (Für int32 wurde kein Verteilungs-Sweep gefahren - gezeigt wird double.)" : "");
}

// ---- 5: Verteilungen als Balken ----
function renderDistBars() {
	const type = state.type === "int32" ? "double" : state.type;
	const dists = Object.keys(DIST_LABELS);
	const n = 1000000;
	const datasets = activeAlgos().map((a) => ({
		label: label(a),
		data: dists.map((d) => {
			const rec = R.find((r) => r.algo === a && r.type === type && r.dist === d && r.n === n);
			return rec ? rec.wall_median * 1000 : null;
		}),
		backgroundColor: COLORS[a],
		borderRadius: 4,
	}));
	makeChart("chart-dist", {
		type: "bar",
		data: { labels: dists.map((d) => DIST_LABELS[d]), datasets },
		options: {
			maintainAspectRatio: false,
			scales: {
				y: { type: "logarithmic", title: { display: true, text: "Median-Laufzeit (ms, log)" }, grid: { color: "#22304a" } },
				x: { grid: { display: false } },
			},
			plugins: { tooltip: { callbacks: { label: (c) => ` ${c.dataset.label}: ${fmtTime(c.parsed.y / 1000)}` } } },
		},
	});
}

// ---- 6: Speicher-Overhead ----
function renderMemory() {
	const sizes = [...new Set(R.filter((r) => r.dist === "random" && r.type === state.type).map((r) => r.n))];
	const n = Math.max(...sizes);
	const algos = activeAlgos();
	const vals = algos.map((a) => {
		const rec = R.find((r) => r.algo === a && r.type === state.type && r.dist === "random" && r.n === n);
		return rec ? rec.mem_delta_bytes / 1024 : null;
	});
	q("#memory-desc").textContent =
		`Zuwachs des Peak-RSS durch das Sortieren (Datenfelder sind vorher angelegt und angefasst) - ` +
		`zufällige Daten, n = ${n.toLocaleString("de-AT")}, Typ ${TYPE_LABELS[state.type]}. ` +
		`Alle Kandidaten sortieren in-place; sichtbar werden Stack-Puffer und Thread-Stacks der parallelen Varianten.`;
	makeChart("chart-memory", {
		type: "bar",
		data: {
			labels: algos.map(label),
			datasets: [{ data: vals, backgroundColor: algos.map((a) => COLORS[a]), borderRadius: 6 }],
		},
		options: {
			indexAxis: "y",
			maintainAspectRatio: false,
			scales: {
				x: { title: { display: true, text: "zusätzlicher Speicher (KiB)" }, beginAtZero: true, grid: { color: "#22304a" } },
				y: { grid: { display: false } },
			},
			plugins: {
				legend: { display: false },
				tooltip: { callbacks: { label: (c) => ` ${fmtBytes(c.parsed.x * 1024)}` } },
			},
		},
	});
}

// ---- 7: Vergleichsoperationen ----
function renderComparisons() {
	const type = state.type;
	const sizes = [...new Set(R.filter((r) => r.dist === "random" && r.type === type).map((r) => r.n))];
	const n = Math.max(...sizes);
	const algos = activeAlgos();
	const vals = algos.map((a) => {
		const rec = R.find((r) => r.algo === a && r.type === type && r.dist === "random" && r.n === n);
		return rec && rec.comparisons > 0 ? rec.comparisons / n : null;
	});
	q("#cmp-desc").textContent =
		`Comparator-Aufrufe pro Element (zufällige Daten, n = ${n.toLocaleString("de-AT")}, Typ ${TYPE_LABELS[type]}). ` +
		`Theoretisches Minimum vergleichsbasierter Sortierung: log2(n!) / n ≈ ${(Math.log2(n) - 1.44).toFixed(1)}. ` +
		`Weniger Vergleiche heißt nicht automatisch schneller - branchless-Varianten tauschen Vergleichszahl gegen Sprungvorhersage.`;
	makeChart("chart-cmp", {
		type: "bar",
		data: {
			labels: algos.map(label),
			datasets: [{ data: vals, backgroundColor: algos.map((a) => COLORS[a]), borderRadius: 6 }],
		},
		options: {
			indexAxis: "y",
			maintainAspectRatio: false,
			scales: {
				x: { title: { display: true, text: "Vergleiche pro Element" }, beginAtZero: true, grid: { color: "#22304a" } },
				y: { grid: { display: false } },
			},
			plugins: {
				legend: { display: false },
				tooltip: { callbacks: { label: (c) => ` ${c.parsed.x.toFixed(1)} Vergleiche/Element (gesamt ${fmtCount(c.parsed.x * n)})` } },
			},
		},
	});
}

// ---- 8: CPU vs. Wall (Parallel-Effizienz) ----
function renderParallel() {
	const sizes = [...new Set(R.filter((r) => r.dist === "random" && r.type === state.type).map((r) => r.n))];
	const n = Math.max(...sizes);
	const algos = activeAlgos();
	const wall = [], cpu = [];
	for (const a of algos) {
		const rec = R.find((r) => r.algo === a && r.type === state.type && r.dist === "random" && r.n === n);
		wall.push(rec ? rec.wall_median * 1000 : null);
		cpu.push(rec ? rec.cpu_median * 1000 : null);
	}
	makeChart("chart-parallel", {
		type: "bar",
		data: {
			labels: algos.map(label),
			datasets: [
				{ label: "Wall-Zeit", data: wall, backgroundColor: "#5b9dff", borderRadius: 4 },
				{ label: "CPU-Zeit (alle Kerne)", data: cpu, backgroundColor: "#ffb84d", borderRadius: 4 },
			],
		},
		options: {
			maintainAspectRatio: false,
			scales: {
				y: { title: { display: true, text: "ms" }, beginAtZero: true, grid: { color: "#22304a" } },
				x: { grid: { display: false } },
			},
			plugins: { tooltip: { callbacks: { label: (c) => ` ${c.dataset.label}: ${fmtTime(c.parsed.y / 1000)}` } } },
		},
	});
}

// ---- blqs+ Erklärsektion mit Code-Schnipseln ----
// Minimales C++-Highlighting: erst nach Kommentaren splitten, dann nur in
// Nicht-Kommentar-Segmenten Schlüsselwörter einfärben (verhindert Doppel-Spans).
function hl(src) {
	const esc = (s) => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
	return src.split(/(\/\/[^\n]*)/g).map((seg) => {
		if (seg.startsWith("//")) return `<span class="c">${esc(seg)}</span>`;
		let e = esc(seg);
		e = e.replace(/\b(template|typename|constexpr|static|inline|return|if|else|while|for|goto|auto|bool|void|int|struct|sizeof)\b/g, '<span class="k">$1</span>');
		e = e.replace(/\b(std|bench|blqs_plus)(::)/g, '<span class="ns">$1</span>$2');
		e = e.replace(/\b(\d[\d_]*)\b/g, '<span class="num">$1</span>');
		return e;
	}).join("");
}

function optBadge(dist) {
	const o = R.find((r) => r.algo === "blqs" && r.type === "double" && r.dist === dist && r.n === 1000000);
	const p = R.find((r) => r.algo === "blqs_plus" && r.type === "double" && r.dist === dist && r.n === 1000000);
	if (!o || !p) return "";
	const f = o.wall_median / p.wall_median;
	const s = (f >= 10 ? f.toFixed(0) : f.toFixed(2)).replace(".", ",");
	return `<span class="badge win">${s}× schneller · ${DIST_LABELS[dist]}</span>`;
}

const OPTIMIZATIONS = [
	{
		title: "1 · Absteigende Läufe erkennen",
		badge: () => optBadge("descending"),
		text: `Das Original prüft in einem O(n)-Vorab-Scan nur, ob die Daten <b>bereits aufsteigend</b>
			sortiert sind. Absteigende Eingaben - in der Praxis häufig (invertierte Zeitstempel,
			"neueste zuerst") - laufen in den vollen O(n&nbsp;log&nbsp;n)-Sort. blqs+ prüft zweiphasig:
			Bricht der Aufsteigend-Scan schon beim allerersten Paar, wird ein Absteigend-Scan versucht
			und der Lauf per <b>std::reverse in O(n)</b> umgedreht. Im Normalfall (gemischte Daten)
			kostet das exakt so viel wie der Original-Scan.`,
		before: {
			cap: "Original", file: "vendor/blqsort/cpp/blqs.h · sort()",
			code: `if (last - first < 2) return;
for (T* p = first + 1; p < last; p++) {
	if (comp(*p, *(p - 1))) goto not_sorted;
}
return;            // bereits aufsteigend
not_sorted:
// absteigend? -> voller O(n log n)-Sort`,
		},
		after: {
			cap: "blqs+", file: "native/algorithms/blqs_plus.h · sort()",
			code: `T* p = first + 1;          // Phase 1 = Original-Scan
while (p < last && !comp(*p, *(p - 1))) p++;
if (p == last) return;     // bereits aufsteigend

if (p == first + 1) {      // Bruch schon beim 1. Paar:
	T* q = first + 1;      // Phase 2: absteigend?
	while (q < last && !comp(*(q - 1), *q)) q++;
	if (q == last) { std::reverse(first, last); return; }
}`,
		},
	},
	{
		title: "2 · Pivot-Sample-Jitter",
		badge: () => '<span class="badge info">Robustheit gegen präparierte Eingaben</span>',
		text: `Die Median-of-Medians-Pivotwahl des Originals liest <b>immer dieselben festen
			Offsets</b> (left[1..25], Mitte ±2, right[-24..0]). Wer die Offsets kennt, kann Eingaben
			konstruieren, die jede Pivot-Wahl in die schiefste Partition treiben - das Original fängt
			das zwar per Heapsort-Fallback ab, zahlt aber dessen deutlich schlechtere Konstanten.
			blqs+ vertauscht vor dem Sampling wenige Elemente <b>innerhalb der Sample-Zonen</b>
			(xorshift64, thread-lokal): gleiche Offsets, gleiche Cache-Zeilen, aber unvorhersagbare
			Werte darauf. Auf den Standard-Verteilungen dieses Benchmarks: messbar kostenlos.`,
		before: {
			cap: "Original", file: "vendor/blqsort/cpp/blqs.h · partition_large()",
			code: `// IMMER dieselben festen Sample-Positionen:
med5(left[1],  left[2],  left[3],  left[4],  left[5],  comp);
med5(left[11], left[12], left[13], left[14], left[15], comp);
med5(left[21], left[22], left[23], left[24], left[25], comp);
med5(pivp[-2], pivp[-1], piv, pivp[1], pivp[2], comp);
// ... rechte Seite genauso ...
med7(left[3], left[13], left[23], piv,
     right[-22], right[-12], right[-2], comp);`,
		},
		after: {
			cap: "blqs+", file: "native/algorithms/blqs_plus.h · jitter_samples()",
			code: `static inline void jitter_samples(T* left, T* right) {
	auto& rng = jitter_rng();     // xorshift64, thread-lokal
	for (int k = 0; k < 3; k++)   // Werte in der Zone mischen
		std::swap(left[1 + rng.bounded(25)],
		          left[1 + rng.bounded(25)]);
	// ... Mitte und rechte Zone genauso ...
}

T* partition_large(T* left, T* right, Compare comp) {
	jitter_samples(left, right);  // Offsets fix, Werte nicht
	// ... Median-Auswahl unverändert wie im Original ...`,
		},
	},
	{
		title: "3 · Proaktive 3-Wege-Partition bei dominantem Wert",
		badge: () => optBadge("few_unique"),
		text: `Das Original reagiert auf Duplikate erst, <b>nachdem</b> eine Partition schief gegangen
			ist: Duplikate einsammeln, zweite Chance, notfalls Heapsort. blqs+ sondiert <b>vorher</b>
			mit 24 Stichproben, ob ein einzelner Wert den Bereich dominiert (≥&nbsp;75&nbsp;%), und
			erledigt ihn dann direkt mit einer Dutch-Flag-Partition: der komplette Gleich-Block
			[lt&nbsp;..&nbsp;gt] ist danach <b>endgültig fertig</b> und wird nie wieder angefasst.
			Das greift vor allem in tieferen Rekursionsebenen duplikatlastiger Daten, wo Teilbereiche
			zunehmend von einem Wert dominiert werden.`,
		before: {
			cap: "Original (reaktiv)", file: "vendor/blqsort/cpp/blqs.h · blqsort()",
			code: `T* mid = partition_large(left, right, comp);

if (mid - left < partszm1 / 16) {  // Partition WAR schon schief
	// Duplikate erst jetzt einsammeln:
	for (T* p = mid; p <= right; p++)
		if (!comp(piv, *p)) { std::swap(*mid, *p); mid++; }
	// ... zweite Partition, sonst Heapsort-Fallback ...
}`,
		},
		after: {
			cap: "blqs+ (proaktiv)", file: "native/algorithms/blqs_plus.h · blqsort()",
			code: `// 24 Sonden VOR der Partition: dominiert ein Wert?
bool sample_suggests_duplicates(T* l, T* r, const T& cand, ...) {
	ptrdiff_t stride = std::max<ptrdiff_t>(1, (r - l) / 24);
	int equal = 0, total = 0;
	for (T* p = l; p <= r && total < 24; p += stride, total++)
		if (!comp(*p, cand) && !comp(cand, *p)) equal++;
	return total > 0 && equal * 4 >= total * 3;  // >= 75 %
}

if (sample_suggests_duplicates(left, right, *pivp0, comp)) {
	auto pr = bench::partition_three_way(left, right, *pivp0, comp);
	// [lt .. gt] == Pivot: dieser Block ist ENDGÜLTIG fertig
}`,
		},
	},
	{
		title: "4 · Cache-budgetierte Stack-Puffer",
		badge: () => '<span class="badge info">greift bei 9-16-Byte-Typen · double/int32 unverändert</span>',
		text: `Die Hilfspuffer des Originals sind feste <b>Elementzahlen</b> - der Stack-Verbrauch
			wächst also linear mit sizeof(T): bei einem 16-Byte-Typ (z.&nbsp;B. __int128, Paare)
			belegt der 1024-Element-Puffer 16&nbsp;KiB und konkurriert mit den eigentlichen Daten um
			den L1-Cache. blqs+ rechnet die Puffergrößen aus einem festen <b>Byte-Budget</b>. Für die
			8-Byte-Typen, auf die das Original getunt ist, ergeben sich exakt dieselben Konstanten
			(bewusst: keine Regression möglich) - größere Typen bekommen automatisch kleinere Puffer.`,
		before: {
			cap: "Original", file: "vendor/blqsort/cpp/blqs.h",
			code: `constexpr int SWSZ      = 512;   // Elemente, egal wie
constexpr int SMALLPART = 1024;  // gross T ist
// ...
T swbuf[SMALLPART];  // 16-Byte-T -> 16 KiB Stack (L1-Druck)`,
		},
		after: {
			cap: "blqs+", file: "native/algorithms/blqs_plus.h",
			code: `constexpr int cache_budget_count(size_t elem, int bytes,
                                 int lo, int hi) {
	int c = int(bytes / elem);
	return c < lo ? lo : (c > hi ? hi : c);
}
template <typename T> constexpr int SWSZ_FOR =
	cache_budget_count(sizeof(T), 4096, 64, 512);
template <typename T> constexpr int SMALLPART_FOR =
	cache_budget_count(sizeof(T), 8192, 128, 1024);
// double: 512/1024 wie im Original - 16-Byte-Typen: halbiert`,
		},
	},
];

function renderOptimizations() {
	const host = q("#opt-cards");
	host.innerHTML = OPTIMIZATIONS.map((o) => `
		<div class="opt-card">
			<h3>${o.title} ${o.badge()}</h3>
			<p>${o.text}</p>
			<div class="code-compare">
				<div class="code-block">
					<div class="cap"><span>${o.before.cap}</span><span class="file">${o.before.file}</span></div>
					<pre>${hl(o.before.code)}</pre>
				</div>
				<div class="code-block">
					<div class="cap"><span>${o.after.cap}</span><span class="file">${o.after.file}</span></div>
					<pre>${hl(o.after.code)}</pre>
				</div>
			</div>
		</div>`).join("");
}

// ---- 9: Datentabelle ----
let sortKey = "wall_median", sortAsc = true;
function renderTable() {
	const cols = [
		["algo", "Algorithmus"], ["type", "Typ"], ["dist", "Verteilung"], ["n", "n"],
		["wall_median", "Median"], ["wall_min", "Minimum"], ["cpu_median", "CPU"],
		["mem_delta_bytes", "Speicher Δ"], ["comparisons", "Vergleiche"],
	];
	const rowsAll = R.filter((r) => state.enabled.has(r.algo)).slice().sort((a, b) => {
		const va = a[sortKey], vb = b[sortKey];
		const cmp = typeof va === "string" ? va.localeCompare(vb) : va - vb;
		return sortAsc ? cmp : -cmp;
	});
	let html = `<table class="data"><thead><tr>`;
	for (const [k, lbl] of cols)
		html += `<th data-k="${k}">${lbl}${sortKey === k ? (sortAsc ? " ▲" : " ▼") : ""}</th>`;
	html += `</tr></thead><tbody>`;
	for (const r of rowsAll) {
		html += `<tr>
			<td>${label(r.algo)}</td><td>${r.type}</td><td>${DIST_LABELS[r.dist] ?? r.dist}</td>
			<td>${r.n.toLocaleString("de-AT")}</td>
			<td>${fmtTime(r.wall_median)}</td><td>${fmtTime(r.wall_min)}</td><td>${fmtTime(r.cpu_median)}</td>
			<td>${fmtBytes(r.mem_delta_bytes)}</td>
			<td>${r.comparisons > 0 ? fmtCount(r.comparisons) : "-"}</td></tr>`;
	}
	html += `</tbody></table>`;
	q("#table").innerHTML = html;
	q("#table").querySelectorAll("th").forEach((th) => {
		th.onclick = () => {
			const k = th.dataset.k;
			if (sortKey === k) sortAsc = !sortAsc;
			else { sortKey = k; sortAsc = true; }
			renderTable();
		};
	});
}

function exportCsv() {
	const cols = ["algo", "type", "dist", "n", "trials", "wall_median", "wall_min", "cpu_median", "mem_delta_bytes", "peak_rss_bytes", "comparisons", "verified"];
	const lines = [cols.join(";")];
	for (const r of R) lines.push(cols.map((c) => r[c]).join(";"));
	const blob = new Blob([lines.join("\n")], { type: "text/csv" });
	const a = document.createElement("a");
	a.href = URL.createObjectURL(blob);
	a.download = "sortier-benchmark.csv";
	a.click();
	URL.revokeObjectURL(a.href);
}

function exportPng(chartId, name) {
	const chart = charts[chartId];
	if (!chart) return;
	// Export mit dunklem Hintergrund, sonst ist der PNG-Text unlesbar
	const c = document.createElement("canvas");
	c.width = chart.canvas.width; c.height = chart.canvas.height;
	const ctx = c.getContext("2d");
	ctx.fillStyle = "#0f1420";
	ctx.fillRect(0, 0, c.width, c.height);
	ctx.drawImage(chart.canvas, 0, 0);
	const a = document.createElement("a");
	a.href = c.toDataURL("image/png");
	a.download = name + ".png";
	a.click();
}

function renderAll() {
	renderControls();
	renderSpeedup();
	renderScaling();
	renderThroughput();
	renderHeatmap();
	renderDistBars();
	renderMemory();
	renderComparisons();
	renderParallel();
	renderTable();
}

document.addEventListener("DOMContentLoaded", () => {
	renderMeta();
	renderOptimizations(); // statisch: bezieht sich fix auf double / n=1e6
	renderAll();
	q("#csv-btn").onclick = exportCsv;
	document.querySelectorAll("[data-png]").forEach((b) => {
		b.onclick = () => exportPng(b.dataset.png, b.dataset.name);
	});
});
