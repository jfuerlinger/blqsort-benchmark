#!/usr/bin/env node
// make_share.mjs - packt das Dashboard in EINE eigenständige HTML-Datei
// (Chart.js, Daten, CSS und JS inline), die sich per Mail/Chat teilen lässt
// und ohne Server im Browser läuft.  Ausgabe: results/sortier-benchmark.html
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..");
const dash = (f) => readFileSync(join(ROOT, "dashboard", f), "utf8");

// </script> im Inline-Inhalt würde das umgebende <script> beenden
const esc = (js) => js.replace(/<\/script>/gi, "<\\/script>");

let html = dash("index.html");
html = html.replace(
	'<link rel="stylesheet" href="style.css">',
	`<style>\n${dash("style.css")}\n</style>`
);
html = html.replace(
	'<script src="vendor/chart.umd.min.js"></script>',
	`<script>\n${esc(dash("vendor/chart.umd.min.js"))}\n</script>`
);
html = html.replace(
	'<script src="data.js"></script>',
	`<script>\n${esc(dash("data.js"))}\n</script>`
);
html = html.replace(
	'<script src="app.js"></script>',
	`<script>\n${esc(dash("app.js"))}\n</script>`
);

mkdirSync(join(ROOT, "results"), { recursive: true });
const out = join(ROOT, "results", "sortier-benchmark.html");
writeFileSync(out, html);
console.log(`geschrieben: ${out} (${(html.length / 1024).toFixed(0)} KiB)`);
