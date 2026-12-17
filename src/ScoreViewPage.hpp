#pragma once

// The page of `score view`: one HTML file that draws a score as an arrangement.
// Report::view (ScoreFacts.hpp) puts the title, the data, and the text report in the marked places.
// The page has no links to other files, so it also works with no network.

namespace score {

inline const char* viewPage() {
	return R"VIEW(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="light dark">
<title>@@TITLE@@ - score</title>
<style>
.sv {
	--fb-ink: #191919; --fb-ink2: #666666; --fb-line: #d9d9d9;
	--s1: #257de0; --s2: #f47230; --s3: #00b894; --s4: #f2a600;
	--s5: #ee7fac; --s6: #008a17; --s7: #6a4ce2; --s8: #ec4647; --s0: #8a8a8a;
	--ink: var(--foreground, var(--fb-ink));
	--ink2: var(--muted-foreground, var(--fb-ink2));
	--line: var(--border, var(--fb-line));
	font: 13px/1.45 var(--font-sans, system-ui, -apple-system, "Segoe UI", sans-serif);
	color: var(--ink);
}
@media (prefers-color-scheme: dark) {
	.sv {
		--fb-ink: #efefef; --fb-ink2: #9c9c9c; --fb-line: #3a3a3a;
		--s1: #338ced; --s2: #e76624; --s3: #00a888; --s4: #d28e05;
		--s5: #e24d8b; --s6: #0aac23; --s7: #9887ef; --s8: #eb6263; --s0: #777777;
	}
}
.sv h1 { font-size: 16px; margin: 0; font-weight: 600; }
.sv .sub { color: var(--ink2); margin: 2px 0 10px; }
.sv .tools { display: flex; flex-wrap: wrap; gap: 6px 18px; align-items: center; margin-bottom: 8px; color: var(--ink2); font-size: 12px; }
.sv .tools label { display: inline-flex; align-items: center; gap: 6px; }
.sv .tools input { width: 120px; }
.sv .key { display: inline-flex; align-items: center; gap: 5px; white-space: nowrap; }
.sv .grid { position: relative; display: flex; }
.sv .scroll { overflow-x: auto; flex: 1 1 auto; min-width: 0; }
.sv svg { display: block; }
.sv svg text { fill: var(--ink); font: 11px var(--font-sans, system-ui, -apple-system, "Segoe UI", sans-serif); }
.sv svg text.dim { fill: var(--ink2); }
.sv svg text.name { font-size: 12px; }
.sv #plot { outline: none; cursor: crosshair; }
.sv .tip {
	position: absolute; z-index: 2; pointer-events: none; max-width: 300px;
	background: var(--popover, Canvas); color: var(--popover-foreground, CanvasText);
	border: 1px solid var(--line); border-radius: var(--radius, 6px);
	padding: 8px 10px; font-size: 12px; box-shadow: 0 2px 10px rgba(0, 0, 0, .18);
}
.sv .tip .where { font-weight: 600; }
.sv .tip .dim { color: var(--ink2); }
.sv .tip table { border-collapse: collapse; margin-top: 4px; }
.sv .tip td { padding: 0 10px 0 0; vertical-align: top; }
.sv .tip td.v { font-weight: 600; }
.sv .tip .ev { margin-top: 4px; font-family: var(--font-mono, ui-monospace, Menlo, monospace); font-size: 11px; overflow-wrap: anywhere; }
.sv details { margin-top: 12px; }
.sv summary { cursor: pointer; color: var(--ink2); }
.sv pre { font: 11px/1.45 var(--font-mono, ui-monospace, Menlo, monospace); overflow-x: auto; margin: 8px 0 0; }
</style>
</head>
<body>
<div class="sv">
	<h1 id="title"></h1>
	<div class="sub" id="meta"></div>
	<div class="tools">
		<label>Zoom <input type="range" id="zoom" min="4" max="72" step="1" aria-label="Zoom: width of one bar"></label>
		<span class="key"><svg width="14" height="14" aria-hidden="true"><rect x="2" y="7" width="2" height="6" fill="currentColor"/><rect x="6" y="2" width="2" height="11" fill="currentColor"/><rect x="10" y="5" width="2" height="8" fill="currentColor"/></svg>drum hit, height = velocity</span>
		<span class="key"><svg width="16" height="14" aria-hidden="true"><rect x="1" y="4" width="9" height="3" rx="1" fill="currentColor"/><rect x="7" y="9" width="8" height="3" rx="1" fill="currentColor"/></svg>note</span>
		<span class="key"><svg width="18" height="14" aria-hidden="true"><path d="M1 12 L9 3 L17 3" fill="none" stroke="currentColor" stroke-width="1.5"/></svg>control voltage</span>
		<span class="key"><svg width="14" height="14" aria-hidden="true"><rect x="1.5" y="2.5" width="11" height="9" fill="currentColor" fill-opacity=".1" stroke="currentColor" stroke-opacity=".6"/></svg>one-time event</span>
		<span class="key"><svg width="12" height="14" aria-hidden="true"><path d="M6 2 L10 7 L6 12 L2 7 Z" fill="currentColor"/></svg>away from a section change</span>
		<span class="key"><svg width="12" height="14" aria-hidden="true"><path d="M6 2.5 L9.5 7 L6 11.5 L2.5 7 Z" fill="none" stroke="currentColor"/></svg>near a section change</span>
	</div>
	<div class="grid" id="grid">
		<svg id="names" role="presentation"></svg>
		<div class="scroll" id="scroll"><svg id="plot" tabindex="0" role="img"></svg></div>
		<div class="tip" id="tip" hidden></div>
	</div>
	<details>
		<summary>The same facts as text (the output of score check)</summary>
		<pre>@@REPORT@@</pre>
	</details>
</div>
<script type="application/json" id="data">@@DATA@@</script>
<script>
(function () {
	"use strict";
	var D = JSON.parse(document.getElementById("data").textContent);
	var NS = "http://www.w3.org/2000/svg";
	var NAMES = 124, RULER = 18, BAND = 34, MARKS = 18, GAP = 6, WRAP = 64;
	var plot = document.getElementById("plot"), names = document.getElementById("names");
	var scroll = document.getElementById("scroll"), grid = document.getElementById("grid");
	var tip = document.getElementById("tip"), zoom = document.getElementById("zoom");
	var bars = D.length / D.bar, step = 1 / D.clock, cursor = null, userZoom = false, ppb = 12;

	function el(parent, tag, attrs, text) {
		var node = document.createElementNS(NS, tag);
		for (var k in attrs) node.setAttribute(k, attrs[k]);
		if (text !== undefined) node.textContent = text;
		parent.appendChild(node);
		return node;
	}
	function html(parent, tag, cls, text) {
		var node = document.createElement(tag);
		if (cls) node.className = cls;
		if (text !== undefined) node.textContent = text;
		parent.appendChild(node);
		return node;
	}
	function clock(beats) {
		var seconds = 0, from = 0, map = D.tmap || [];
		for (var i = 0; i < map.length && from < beats; i++) {
			var to = Math.min(beats, map[i][0]);
			if (to > from) seconds += (to - from) * map[i][1];
			from = Math.max(from, map[i][0]);
		}
		if (beats > from) seconds += (beats - from) * D.spb;
		var total = Math.round(seconds);
		return Math.floor(total / 60) + ":" + ("0" + total % 60).slice(-2);
	}
	function num(v) { return String(Math.round(v * 100) / 100); }
	function place(t, from) {
		var local = t - (from || 0);
		var bar = Math.floor(local / D.bar + 1e-6);
		var beat = local - bar * D.bar;
		return "bar " + (bar + 1) + (beat > 1e-6 ? " beat " + num(beat + 1) : "");
	}
	var NOTE = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
	function noteName(m) { return NOTE[((m % 12) + 12) % 12] + (Math.floor(m / 12) - 1); }
	function color(section) { return section < 8 ? "var(--s" + (section + 1) + ")" : "var(--s0)"; }

	// The rows: one for each lane. The height depends on the kind of the lane.
	// A row with the names of the chords, if the score has chords.
	var CHORDS = D.chords.length ? 18 : 0;
	var rows = [], y = RULER + BAND + MARKS + CHORDS + GAP;
	D.lanes.forEach(function (lane, i) {
		var h = 20, lo = 0, hi = 1, sub = lane.kind;
		if (lane.kind === "drum") { h = 32; sub = "drum"; }
		if (lane.kind === "note" || lane.kind === "ref") {
			lo = 127; hi = 0;
			lane.notes.forEach(function (n) { n[2].forEach(function (m) { lo = Math.min(lo, m); hi = Math.max(hi, m); }); });
			if (lo > hi) { lo = 60; hi = 60; }
			h = Math.max(30, Math.min(76, (hi - lo) * 3 + 14));
			sub = (lane.kind === "ref" ? "ref " : "") + (lane.notes.length ? noteName(lo) + (hi > lo ? " to " + noteName(hi) : "") : "");
		}
		if (lane.kind === "cv") {
			lo = Infinity; hi = -Infinity;
			lane.cv.forEach(function (p) { lo = Math.min(lo, p[1]); hi = Math.max(hi, p[1]); });
			if (hi - lo < 1e-6) { lo -= 1; hi += 1; }
			h = 38;
			sub = num(lane.min) + " to " + num(lane.max) + " V";
		}
		rows.push({ lane: lane, index: i, y: y, h: h, lo: lo, hi: hi, sub: sub });
		y += h;
	});
	var H = y + 1;

	// One row of the picture has WRAP bars or less. A longer song continues in the next row.
	var systems = Math.max(1, Math.ceil(bars / WRAP - 1e-6)), SH = H + 22;

	function draw() {
		var ppBeat = ppb / D.bar, W = Math.ceil(Math.min(bars, WRAP) * ppb) + 1, total = systems * SH - 22;
		while (plot.firstChild) plot.removeChild(plot.firstChild);
		while (names.firstChild) names.removeChild(names.firstChild);
		plot.setAttribute("width", W); plot.setAttribute("height", total);
		names.setAttribute("width", NAMES); names.setAttribute("height", total);
		names.style.flex = "0 0 " + NAMES + "px";
		for (var n = 0; n < systems; ++n) drawSystem(n, ppBeat);
		cursor = el(plot, "rect", { height: H - RULER, width: Math.max(1, step * ppBeat), fill: "var(--ink)", "fill-opacity": .14, visibility: "hidden" });
		plot.setAttribute("aria-label", D.title + ": " + D.form.length + " sections, " + D.lanes.length + " lanes, " + Math.round(bars) + " bars");
	}

	// Row `n` shows the song from t0 to t1. All marks have the x of the full song: the inner svg shifts and cuts them.
	function drawSystem(n, ppBeat) {
		var t0 = n * WRAP * D.bar, t1 = Math.min(D.length, t0 + WRAP * D.bar);
		var W = Math.ceil((t1 - t0) * ppBeat) + 1;
		var g = el(plot, "svg", { x: 0, y: n * SH, width: W, height: H, viewBox: num(t0 * ppBeat) + " 0 " + W + " " + H });
		var side = el(names, "g", { transform: "translate(0," + n * SH + ")" });
		function X(t) { return t * ppBeat; }
		function starts(t) { return t >= t0 - 1e-6 && t < t1 - 1e-6; }
		function crosses(a, b) { return a < t1 - 1e-6 && b > t0 + 1e-6; }

		// Bar numbers.
		var every = 1;
		[2, 4, 8, 16, 32, 64].forEach(function (k) { if (every * ppb < 34) every = k; });
		for (var b = n * WRAP; b < Math.min(bars, (n + 1) * WRAP); b += every) {
			el(g, "line", { x1: X(b * D.bar) + .5, x2: X(b * D.bar) + .5, y1: RULER - 4, y2: RULER, stroke: "var(--ink2)" });
			el(g, "text", { x: X(b * D.bar) + 3, y: 11, "class": "dim" }, String(b + 1));
		}
		el(side, "text", { x: 0, y: 11, "class": "dim" }, "bar");
		el(side, "text", { x: 0, y: RULER + 14, "class": "dim" }, "section");
		el(side, "text", { x: 0, y: RULER + 28, "class": "dim" }, "slot, time");
		el(side, "text", { x: 0, y: RULER + BAND + 13, "class": "dim" }, "one-time events");

		// Sections. A section that started in the row before has the word "continued".
		D.form.forEach(function (f) {
			if (!crosses(f.a, f.b)) return;
			var a = Math.max(f.a, t0), x = X(a) + 1, w = Math.max(1, X(Math.min(f.b, t1)) - X(a) - 2);
			el(g, "rect", { x: x, y: RULER, width: w, height: BAND, fill: color(f.section), "fill-opacity": .2 });
			el(g, "rect", { x: x, y: RULER, width: w, height: 3, fill: color(f.section) });
			var room = Math.floor((w - 6) / 6.3);
			if (room >= 2) {
				var name = f.name.length > room ? f.name.slice(0, Math.max(1, room - 1)) + "…" : f.name;
				el(g, "text", { x: x + 4, y: RULER + 16, "class": "name", "font-weight": 600 }, name);
				var info = f.a < t0 - 1e-6 ? "continued" : (f.slot ? "slot " + f.slot + ", " : "") + clock(f.a);
				if (info.length > room) info = f.a < t0 - 1e-6 ? "" : (f.slot ? "s" + f.slot : "");
				if (info && info.length <= room) el(g, "text", { x: x + 4, y: RULER + 29, "class": "dim" }, info);
			}
			if (f.a > 0 && starts(f.a))
				el(g, "line", { x1: X(f.a) + .5, x2: X(f.a) + .5, y1: RULER + BAND, y2: H, stroke: "var(--line)" });
		});

		// One-time events: a mark in the top row and a box in the row of the lane.
		D.events.forEach(function (e) {
			if (!crosses(e.a, Math.max(e.b, e.a + step))) return;
			var cx = X(e.a) + Math.max(1.5, X(e.b) - X(e.a)) / 2, cy = RULER + BAND + 9, r = 4.5;
			var d = "M" + cx + " " + (cy - r) + " L" + (cx + r * .8) + " " + cy + " L" + cx + " " + (cy + r) + " L" + (cx - r * .8) + " " + cy + " Z";
			el(g, "path", e.near ? { d: d, fill: "none", stroke: "var(--ink)", "stroke-width": 1 } : { d: d, fill: "var(--ink)" });
			var row = rows[e.lane];
			el(g, "rect", {
				x: X(e.a) + .5, y: row.y + 1.5, width: Math.max(3, X(e.b) - X(e.a) - 1), height: row.h - 3,
				fill: "var(--ink)", "fill-opacity": .1, stroke: "var(--ink)", "stroke-opacity": .55
			});
		});

		// Chords: the name at the start of each chord, if there is room for it.
		if (CHORDS) {
			var cy = RULER + BAND + MARKS, free = -1e9;
			el(side, "text", { x: 0, y: cy + 13, "class": "dim" }, "chords");
			D.chords.forEach(function (c) {
				if (!crosses(c.a, c.b)) return;
				var x = X(Math.max(c.a, t0));
				if (starts(c.a)) el(g, "line", { x1: x + .5, x2: x + .5, y1: cy + 2, y2: cy + CHORDS - 2, stroke: "var(--ink2)" });
				if (x + 3 < free) return;
				el(g, "text", { x: x + 3, y: cy + 13 }, c.name);
				free = x + 3 + c.name.length * 6.4 + 6;
			});
		}

		// Lanes.
		rows.forEach(function (row) {
			var lane = row.lane, base = row.y + row.h - 3, quiet = lane.kind === "ref" ? .45 : .85;
			el(side, "text", { x: 0, y: row.y + row.h / 2 + 4, "class": "name" }, lane.name);
			el(side, "text", { x: NAMES - 8, y: row.y + row.h / 2 + 4, "class": "dim", "text-anchor": "end" }, row.sub);
			el(side, "line", { x1: 0, x2: NAMES, y1: row.y + row.h + .5, y2: row.y + row.h + .5, stroke: "var(--line)" });
			el(g, "line", { x1: X(t0), x2: X(t1) + 1, y1: row.y + row.h + .5, y2: row.y + row.h + .5, stroke: "var(--line)" });
			var w = Math.max(1.5, Math.min(4, step * ppBeat * .7)), path = "";
			function bar(a, b, top, height) {
				var width = num(Math.max(1.5, X(b) - X(a) - .5));
				path += "M" + num(X(a)) + " " + num(top) + "h" + width + "v" + num(height) + "h-" + width + "Z";
			}
			if (lane.kind === "drum" || lane.kind === "trig") {
				lane.hits.forEach(function (hit) {
					if (!starts(hit[0])) return;
					var h = 4 + (row.h - 8) * hit[1] / 127;
					path += "M" + num(X(hit[0])) + " " + num(base - h) + "h" + num(w) + "v" + num(h) + "h-" + num(w) + "Z";
				});
			}
			else if (lane.kind === "note" || lane.kind === "ref") {
				var span = Math.max(1, row.hi - row.lo), room = row.h - 12;
				lane.notes.forEach(function (note) {
					if (!crosses(note[0], note[1])) return;
					note[2].forEach(function (m) { bar(note[0], note[1], row.y + 5 + room * (1 - (m - row.lo) / span), 3); });
				});
			}
			else if (lane.kind === "gate") {
				lane.gates.forEach(function (gate) {
					if (crosses(gate[0], gate[1])) bar(gate[0], gate[1], row.y + 5, row.h - 10);
				});
			}
			else if (lane.kind === "cv") {
				lane.cv.forEach(function (p, i) {
					path += (i ? "L" : "M") + num(X(p[0])) + " " + num(row.y + 5 + (row.h - 10) * (1 - (p[1] - row.lo) / (row.hi - row.lo)));
				});
			}
			if (path && lane.kind === "cv")
				el(g, "path", { d: path, fill: "none", stroke: "var(--ink)", "stroke-width": 1.5, "stroke-linejoin": "round" });
			else if (path)
				el(g, "path", { d: path, fill: "var(--ink)", "fill-opacity": quiet });
		});
	}

	function cvAt(lane, t) {
		var p = lane.cv, v = p.length ? p[0][1] : 0;
		for (var i = 1; i < p.length && p[i - 1][0] <= t; ++i) {
			if (p[i][0] > t) return p[i - 1][1] + (p[i][1] - p[i - 1][1]) * (t - p[i - 1][0]) / (p[i][0] - p[i - 1][0]);
			v = p[i][1];
		}
		return v;
	}

	// The row of the picture that has the time `t`.
	function rowOf(t) { return Math.max(0, Math.min(systems - 1, Math.floor(t / (WRAP * D.bar) + 1e-6))); }

	// The facts at one step, for all lanes.
	var at = 0;
	function show(t, px, py) {
		at = Math.max(0, Math.min(D.length - step, Math.floor(t / step + 1e-6) * step));
		var a = at, b = at + step, ppBeat = ppb / D.bar, n = rowOf(a);
		cursor.setAttribute("x", (a - n * WRAP * D.bar) * ppBeat);
		cursor.setAttribute("y", n * SH + RULER);
		cursor.setAttribute("visibility", "visible");
		while (tip.firstChild) tip.removeChild(tip.firstChild);
		html(tip, "div", "where", place(a));
		var f = null;
		D.form.forEach(function (x) { if (a >= x.a - 1e-6 && a < x.b - 1e-6) f = x; });
		if (f) {
			var chord = "";
			D.chords.forEach(function (c) { if (a >= c.a - 1e-6 && a < c.b - 1e-6) chord = c.name; });
			html(tip, "div", "dim", f.name + " " + place(a, f.a) + ", " + clock(a) + (f.slot ? ", slot " + f.slot : "") + (chord ? ", chord " + chord : ""));
			if (f.voices) html(tip, "div", "dim", "voices of this section: " + f.voices);
		}
		var table = html(tip, "table");
		D.lanes.forEach(function (lane) {
			var value = "";
			if (lane.kind === "drum" || lane.kind === "trig")
				lane.hits.forEach(function (h) { if (h[0] >= a - 1e-6 && h[0] < b - 1e-6) value = lane.kind === "drum" ? "velocity " + h[1] : "trigger"; });
			else if (lane.kind === "note" || lane.kind === "ref")
				lane.notes.forEach(function (n) { if (n[0] < b - 1e-6 && n[1] > a + 1e-6) value = n[2].map(noteName).join(" + "); });
			else if (lane.kind === "gate")
				lane.gates.forEach(function (g) { if (g[0] < b - 1e-6 && g[1] > a + 1e-6) value = "high"; });
			else if (lane.kind === "cv")
				value = num(cvAt(lane, a)) + " V";
			var tr = html(table, "tr");
			html(tr, "td", "v", value || "–");
			html(tr, "td", "dim", lane.name);
		});
		D.events.forEach(function (e) {
			if (e.a < b - 1e-6 && Math.max(e.b, e.a + step) > a + 1e-6)
				html(tip, "div", "ev", "one-time, line " + e.line + ": " + e.text);
		});
		tip.hidden = false;
		var box = grid.getBoundingClientRect(), w = tip.offsetWidth, h = tip.offsetHeight;
		var left = px - box.left + 14, top = py - box.top + 14;
		if (left + w > box.width) left = Math.max(0, px - box.left - w - 14);
		if (top + h > box.height) top = Math.max(0, box.height - h);
		tip.style.left = left + "px";
		tip.style.top = top + "px";
	}
	function hide() {
		tip.hidden = true;
		if (cursor) cursor.setAttribute("visibility", "hidden");
	}

	plot.addEventListener("pointermove", function (e) {
		var box = plot.getBoundingClientRect();
		var n = Math.max(0, Math.min(systems - 1, Math.floor((e.clientY - box.top) / SH)));
		var t = n * WRAP * D.bar + (e.clientX - box.left) / (ppb / D.bar);
		// The last row can be shorter than the others: there is no song to the right of its end.
		if (t >= Math.min(D.length, (n + 1) * WRAP * D.bar)) { hide(); return; }
		show(t, e.clientX, e.clientY);
	});
	plot.addEventListener("pointerleave", hide);
	plot.addEventListener("blur", hide);
	plot.addEventListener("keydown", function (e) {
		var move = { ArrowLeft: -step, ArrowRight: step, PageUp: -D.bar, PageDown: D.bar }[e.key];
		if (move === undefined) return;
		e.preventDefault();
		var t = Math.max(0, Math.min(D.length - step, tip.hidden ? at : at + move)), n = rowOf(t);
		var x = (t - n * WRAP * D.bar) * ppb / D.bar;
		if (x < scroll.scrollLeft || x > scroll.scrollLeft + scroll.clientWidth - 20) scroll.scrollLeft = Math.max(0, x - scroll.clientWidth / 2);
		var box = plot.getBoundingClientRect();
		show(t, box.left + x, box.top + n * SH + RULER + BAND);
	});

	function fit() {
		var room = Math.max(120, grid.clientWidth - NAMES - 2);
		ppb = Math.max(4, Math.min(72, Math.floor(room / Math.min(bars, WRAP) * 10) / 10));
		zoom.value = Math.round(ppb);
	}
	zoom.addEventListener("input", function () { userZoom = true; ppb = Number(zoom.value); hide(); draw(); });
	window.addEventListener("resize", function () { if (!userZoom) { fit(); hide(); draw(); } });

	document.getElementById("title").textContent = D.title;
	document.getElementById("meta").textContent = D.meta;
	fit();
	draw();
})();
</script>
</body>
</html>
)VIEW";
}

}  // namespace score
