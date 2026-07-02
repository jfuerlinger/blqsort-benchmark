# Quicksort-Benchmark: blqsort, blqs+ & weitere Varianten

Test- und Vergleichsumgebung für [chkas/blqsort](https://github.com/chkas/blqsort)
(branchless Quicksort von Christof Kaser, MIT) - mit einer eigenen optimierten
Ableitung (**blqs+**), vier weiteren Quicksort-Varianten und einem teilbaren
HTML-Dashboard für die grafische Gegenüberstellung.

### 📊 [Dashboard direkt öffnen (live, ohne Clone)](https://jfuerlinger.github.io/blqsort-benchmark/results/sortier-benchmark.html)

Läuft komplett im Browser, keine Installation nötig. Alternative, falls GitHub
Pages gerade nicht erreichbar ist: [Preview via htmlpreview.github.io](https://htmlpreview.github.io/?https://github.com/jfuerlinger/blqsort-benchmark/blob/main/results/sortier-benchmark.html).
Zum lokalen Öffnen genügt auch ein simples Herunterladen von
[`results/sortier-benchmark.html`](results/sortier-benchmark.html) - die Datei
ist vollständig eigenständig (Chart.js + Messdaten inline) und braucht keinen Server.

## Schnellstart

```bash
cd native
make test          # Korrektheits-Gate: 4800 Checks über alle Algorithmen
cd ..
node scripts/run_benchmarks.mjs   # kompletter Benchmark-Sweep (~2 min)
node scripts/make_share.mjs       # baut die teilbare Einzeldatei
open dashboard/index.html         # Dashboard lokal öffnen
```

**Teilen:** `results/sortier-benchmark.html` ist eine einzige eigenständige
HTML-Datei (Chart.js, Daten, Stile inline, ~300 KiB) - per Mail/Chat verschicken,
Empfänger öffnet sie einfach im Browser, ganz ohne Server oder Internet.

## Projektstruktur

```
vendor/blqsort/          Original-Repository, unverändert (MIT, C. Kaser)
native/algorithms/       common.h, generators.hpp + die 5 neuen Sortier-Header
native/bench/            Benchmark-Harness, Korrektheitstest, Algorithmus-Anbindung
native/Makefile          make | make test | make test-san (ASan+UBSan)
scripts/run_benchmarks.mjs   führt die Messmatrix aus -> results/ + dashboard/data.js
scripts/make_share.mjs       packt das Dashboard in eine teilbare Einzeldatei
dashboard/               Offline-Dashboard (index.html + Chart.js lokal)
results/                 results.json (Rohdaten) + sortier-benchmark.html (Share)
```

## Die Kandidaten

| Algorithmus | Quelle | Kernidee |
| :--- | :--- | :--- |
| `std_sort` | libc++ | Referenz (auf Apple inzwischen selbst branchless) |
| `blqs` | Original, vendored | branchless Partition über Stack-Puffer, Sortiernetzwerke ≤ 16, Median-of-Medians, Heapsort-Fallback |
| `blqs_mt` | Original, vendored | dasselbe multi-threaded (detached Threads + globaler Zähler) |
| **`blqs_plus`** | eigener Fork | Original + 4 gezielte Verbesserungen (siehe unten) |
| `dual_pivot` | eigene Implementierung | Yaroslavskiy-Schema (Javas `Arrays.sort`): 2 Pivots, 3 Regionen pro Pass, Gleich-Pivot-Erkennung, Introsort-Fallback |
| `three_way` | eigene Implementierung | Dijkstra Dutch-Flag "fat pivot": Duplikate werden pro Pass komplett erledigt, Ninther-Pivot, Introsort-Fallback |
| `pdq` | Strategie nach [orlp/pdqsort](https://github.com/orlp/pdqsort) (zlib) | pattern-defeating: partial-insertion bei schon partitionierten Bereichen, `partition_left`-Sprung über Duplikate, deterministische Pattern-Breaker-Swaps |
| `par_qs` | eigene Implementierung | strukturiertes Fork-Join über dem blqs_plus-Kern; branchless Top-Level-Splits, Thread-Budget, Grain-Size |

### Die 4 Verbesserungen in blqs+

1. **Descending-Erkennung** - das Original erkennt im O(n)-Vorab-Scan nur bereits
   aufsteigende Daten. blqs+ prüft zweiphasig (Kosten im Normalfall identisch)
   auch auf absteigende Läufe und dreht sie per `std::reverse` um:
   **~45× schneller** bei absteigenden Eingaben.
2. **Pivot-Sample-Jitter** - die Median-of-Medians-Auswahl des Originals sampelt
   immer dieselben festen Offsets; präparierte Eingaben können so jede Pivot-Wahl
   sabotieren. blqs+ tauscht vor dem Sampling wenige Elemente per xorshift-RNG
   innerhalb der Sample-Zonen - gleiche Cache-Freundlichkeit, aber
   unvorhersagbare Werte auf den Sample-Positionen.
3. **Proaktive 3-Wege-Partition** - erkennt per 24-Punkte-Stichprobe (Schwelle:
   ≥ 75 % gleich), wenn ein Bereich von einem Wert dominiert wird, und räumt die
   Duplikate in einem Dutch-Flag-Pass ab, statt eine zum Scheitern verurteilte
   2-Wege-Partition zu bezahlen. Greift vor allem in tieferen Rekursionsebenen
   duplikatlastiger Daten: **~1,5× schneller** bei `few_unique`.
4. **Cache-budgetierte Puffer** - `SWSZ`/`SMALLPART` sind im Original feste
   Elementzahlen; bei größeren Typen sprengt der Stack-Puffer damit die L1-Größe.
   blqs+ rechnet die Puffer aus einem festen Byte-Budget (für 8-Byte-Typen exakt
   die Originalwerte, für größere automatisch kleiner).

Der Weg dahin war messgetrieben: Die erste Fassung von Verbesserung 3 (Schwelle
25 %) machte `few_unique` **langsamer** (7,9 ms statt 3,5 ms), weil die branchless
Partition des Originals moderate Duplikatzahlen besser verkraftet als ein branchy
Dutch-Flag-Pass - die Benchmark-Umgebung hat die Regression sofort gezeigt, die
75-%-Schwelle behebt sie und holt zusätzlich Gewinn heraus. Ebenso bei `par_qs`:
Mit branchy Top-Level-Partition gab es **null** Parallelgewinn (Amdahl - der
sequenzielle Split kostete so viel wie das ganze Sortieren); mit branchless
Splits skaliert es auf ~7×.

## Messmethodik

- **Ein Prozess pro Konfiguration** (Algorithmus × Typ × Verteilung × Größe):
  ehrliche Peak-RSS-Zuordnung, keine Cache-/JIT-Verschleppung zwischen Kandidaten.
- **Laufzeit**: Median und Minimum über 3-5 Läufe (Daten-Reset zwischen Läufen
  unbemessen), Wall- und CPU-Zeit getrennt (zeigt Parallel-Effizienz).
- **Speicher**: Peak-RSS-Zuwachs durch das Sortieren; die Datenfelder werden
  vorher angelegt und angefasst, sichtbar bleiben Stack-Puffer und Thread-Stacks.
- **Vergleiche**: Comparator-Aufrufe aus einem separaten, unbemessenen Zähl-Lauf.
- **Verifikation**: jede Ausgabe wird gegen ein unabhängig sortiertes
  Schlüssel-Array geprüft (sortiert **und** Permutation der Eingabe); der Sweep
  bricht bei Fehlern ab.
- **Datentypen**: `double` (8 B, branchless-Buffer-Pfad), `int32` (4 B),
  32-Byte-Struct (BlockQuicksort-Pfad des Originals).
- **Verteilungen**: zufällig, auf-/absteigend, fast sortiert, wenige Werte
  (8 unique), alle gleich, Orgelpfeife - jede zielt auf eine konkrete Optimierung.
- **Korrektheits-Gate** (`make test`): 4800 Checks, Größen rund um alle internen
  Schwellwerte (16/24/32/512/1024/65536/1e6); `make test-san` läuft dasselbe
  unter AddressSanitizer + UBSan.

## Erweitern

- **Neuer Algorithmus**: Header in `native/algorithms/` anlegen,
  in `native/bench/iface.h` deklarieren (`BENCH_DECLARE_ALGO`) und in
  `all_algos()` eintragen, in `algo_std_and_new.cpp` per `BENCH_DEFINE_ALGO`
  anbinden, Namen in `ALGOS`/`ALGO_LABELS` in `scripts/run_benchmarks.mjs` und
  `ALGO_ORDER`/`COLORS` in `dashboard/app.js` ergänzen.
- **Neue Verteilung**: `native/algorithms/generators.hpp` + `DISTS`
  im Runner + `DIST_LABELS` im Dashboard.
- **Neue Größen/Typen**: Konstanten am Kopf von `scripts/run_benchmarks.mjs`.

## Lizenz & Attribution

- `vendor/blqsort/`: MIT, © Christof Kaser - unverändert vendored.
- `blqs_plus.h` ist ein gekennzeichneter Fork davon (MIT beibehalten).
- `pdq_qsort.h` reimplementiert kompakt die Strategie von Orson Peters' pdqsort
  (zlib-Lizenz) ohne dessen branchless Block-Partition.
- Übriger Code dieses Projekts: MIT.
