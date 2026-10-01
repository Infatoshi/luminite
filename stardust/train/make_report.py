"""make_report.py DATA.json GIF OUT.html: render the RL run report."""
import base64
import json
import sys

data = json.load(open(sys.argv[1]))
gif = base64.b64encode(open(sys.argv[2], "rb").read()).decode()
out = sys.argv[3]

HISTORY = [
    ("t1–t4", "First env: aimed-tape identity, sword plus pickaxe and axe, reward = damage, kills, damage taken",
     "Every episode ended on an unported path (tree shaking, grass conversion). With the sword only, kills stayed at the random level (about 3 per 1,000 steps)."),
    ("probe", "Counted monsters and distances under random play",
     "No NPC counted as hostile: these Blue Slimes have 6 life and 0 damage, so <code>damage &gt; 0</code> matched nothing. Monster now means not town, not friendly, not catchable. Added aim 8 = nearest monster."),
    ("scripted", "A walk-right script to find the travel ceiling",
     "The player never moved. On the headless oracle Player.Update stops at ManageSpecialBiomeVisuals before any movement, and the port reproduces that. Added an RL locomotion step (HorizontalMovement, JumpMovement, gravity, DryCollision through the verified tile collision), not oracle-verified."),
    ("h1, r1", "Locomotion on; hunt (shaping toward slimes) and travel (rightward progress) rewards",
     "Travel learned to run right and then hit unported water spawns and bait drops on 97% of episodes. Hunt hit a world event (desert fossil PlaceTile) 1,244 times."),
    ("h2, h3", "Journey-mode world tile update rate 0 (no random tile growth), penalty for unported endings",
     "Fossil gone and the tick ran faster, but the agent learned to approach rather than kill. Kills held at about 2.9 while hitting critters and cutting grass raised errors to 30–55%."),
    ("L1", "Swing readiness, swing progress, in-reach flag and nearest-monster distance added to observations; +0.3 per landed hit",
     "Same plateau, because the errors still truncated episodes."),
    ("L2, L3", "Arena: cuttable plants cleared once at load, critters despawned each tick",
     "Zero errors for random play. Learning took off: kills rose past the scripted hunter."),
]


def table(rows, head):
    h = "".join(f"<th>{x}</th>" for x in head)
    b = "".join("<tr>" + "".join(f"<td>{c}</td>" for c in r) + "</tr>" for r in rows)
    return f'<div class="tablewrap"><table><thead><tr>{h}</tr></thead><tbody>{b}</tbody></table></div>'


hist = table([(a, b, c) for a, b, c in HISTORY], ["Run", "Change", "What it showed"])
ev = data["eval"]
ev_rows = [(r["name"], f'{r["kills"]:.2f}', f'{r["hits"]:.2f}' if r["hits"] else "–", r["note"]) for r in ev]
evt = table(ev_rows, ["Policy", "Kills / 1,000 steps", "Hits / 1,000 steps", "How measured"])

html = f"""<title>Luminite RL Run</title>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Bricolage+Grotesque:opsz,wght@12..96,600;12..96,700&family=Public+Sans:ital,wght@0,400;0,600;1,400&family=JetBrains+Mono:wght@400;600&display=swap">
<style>
/* Layout: one reading column with full-width figures; result first, then how it got there. */
:root {{
  --bg: #f2f4f3; --surface: #ffffff; --ink: #1b2221; --muted: #5a6763; --rule: #d3dbd7;
  --slime: #2f6fd6; --gold: #b5832a; --grass: #2f8f4e; --ghost: #9aa5a1;
  --display: "Bricolage Grotesque", "Avenir Next", system-ui, sans-serif;
  --body: "Public Sans", "Helvetica Neue", Arial, sans-serif;
  --mono: "JetBrains Mono", ui-monospace, Menlo, monospace;
}}
@media (prefers-color-scheme: dark) {{ :root:not([data-theme="light"]) {{
  --bg: #121716; --surface: #1a201f; --ink: #e3eae7; --muted: #98a7a1; --rule: #2d3734;
  --slime: #7aa6f0; --gold: #d8ab55; --grass: #5cc27e; --ghost: #5e6b67; color-scheme: dark; }} }}
:root[data-theme="dark"] {{ --bg: #121716; --surface: #1a201f; --ink: #e3eae7; --muted: #98a7a1; --rule: #2d3734;
  --slime: #7aa6f0; --gold: #d8ab55; --grass: #5cc27e; --ghost: #5e6b67; color-scheme: dark; }}
* {{ box-sizing: border-box; }}
body {{ background: var(--bg); color: var(--ink); font: 16px/1.6 var(--body); }}
.wrap {{ max-width: 980px; margin: 0 auto; padding-inline: 20px; padding-block: 40px 72px; display: grid; gap: 44px; }}
.col {{ max-width: 72ch; }}
h1 {{ font: 700 clamp(2rem, 5vw, 3rem)/1.05 var(--display); margin: 0; text-wrap: balance; }}
h2 {{ font: 700 1.5rem/1.2 var(--display); margin: 0 0 12px; text-wrap: balance; }}
h3 {{ font: 600 1.05rem/1.3 var(--body); margin: 18px 0 6px; }}
p {{ margin: 0 0 12px; }}
.eyebrow {{ font: 600 0.75rem/1 var(--mono); letter-spacing: 0.08em; text-transform: uppercase; color: var(--muted); margin-bottom: 12px; }}
.lede {{ font-size: 1.15rem; max-width: 64ch; margin-top: 14px; }}
.meta, .note {{ color: var(--muted); font-size: 0.9rem; }}
code {{ font-family: var(--mono); font-size: 0.88em; }}
.stats {{ display: grid; grid-template-columns: repeat(auto-fit, minmax(200px, 1fr)); gap: 1px; background: var(--rule); border: 1px solid var(--rule); border-radius: 6px; overflow: hidden; }}
.stat {{ background: var(--surface); padding: 16px 18px; display: grid; gap: 4px; align-content: start; }}
.stat b {{ font: 700 1.9rem/1.1 var(--display); font-variant-numeric: tabular-nums; }}
.stat span {{ color: var(--muted); font-size: 0.88rem; }}
.tablewrap {{ overflow-x: auto; }}
table {{ border-collapse: collapse; width: 100%; font-size: 0.92rem; font-variant-numeric: tabular-nums; }}
th, td {{ text-align: left; padding: 7px 10px; border-bottom: 1px solid var(--rule); vertical-align: top; }}
th {{ font: 600 0.72rem/1.3 var(--mono); text-transform: uppercase; letter-spacing: 0.06em; color: var(--muted); }}
.chart {{ background: var(--surface); border: 1px solid var(--rule); border-radius: 6px; padding: 14px; }}
.chart svg {{ width: 100%; height: auto; display: block; }}
.legend {{ display: flex; flex-wrap: wrap; gap: 16px; font-size: 0.85rem; color: var(--muted); margin-top: 8px; }}
.legend i {{ display: inline-block; width: 14px; height: 3px; margin-right: 6px; vertical-align: middle; }}
.split {{ display: grid; grid-template-columns: repeat(auto-fit, minmax(300px, 1fr)); gap: 20px; align-items: start; }}
.split > * {{ min-width: 0; }}
figure {{ margin: 0; }}
figure img {{ width: 100%; image-rendering: pixelated; border: 1px solid var(--rule); border-radius: 4px; display: block; }}
figcaption {{ color: var(--muted); font-size: 0.85rem; margin-top: 6px; }}
ol, ul {{ padding-left: 1.3em; margin: 0; display: grid; gap: 8px; }}
</style>
<div class="wrap">
<header class="col">
  <div class="eyebrow">Luminite · RL on the native Terraria tick · {data['date']}</div>
  <h1>Luminite RL Run</h1>
  <p class="lede">{data['lede']}</p>
  <p class="meta">{data['meta']}</p>
</header>
<section class="stats" aria-label="Headline numbers">{''.join(f'<div class="stat"><b>{v}</b><span>{k}</span></div>' for k, v in data['stats'])}</section>
<section>
  <div class="col"><h2>What the agent learned to hit</h2><p>{data['task']}</p></div>
  <div class="split">
    <figure><img alt="Animated tile map of the trained agent hunting slimes" src="data:image/gif;base64,{gif}"><figcaption>{data['gif_caption']}</figcaption></figure>
    <div>{evt}<p class="note">{data['eval_note']}</p></div>
  </div>
</section>
<section>
  <div class="col"><h2>Learning curve</h2><p>{data['curve_text']}</p></div>
  <div class="chart"><svg id="curve" viewBox="0 0 900 380" role="img" aria-label="Kills per episode against environment steps"></svg>
  <div class="legend">{''.join(f'<span><i style="background:{c}"></i>{n}</span>' for n, c in data['legend'])}</div></div>
</section>
<section class="col"><h2>Debugging the environment and the reward</h2><p>The first versions were bad in instructive ways. Each row is one change and what the next run showed.</p></section>
<section>{hist}</section>
<section class="col"><h2>The trainer and the sim</h2>{data['system_html']}</section>
<section class="col"><h2>Bottlenecks now</h2><ol>{''.join(f'<li>{x}</li>' for x in data['bottlenecks'])}</ol></section>
<section class="col"><h2>What is verified and what is not</h2>{data['verified_html']}</section>
<section class="col"><h2>Next</h2><ol>{''.join(f'<li>{x}</li>' for x in data['next'])}</ol></section>
</div>
<script>
(function () {{
  var D = {json.dumps(data['curves'])};
  var H = {json.dumps(data['hlines'])};
  var svg = document.getElementById("curve"), NS = "http://www.w3.org/2000/svg";
  var L = 70, R = 880, T = 16, B = 330;
  var xmax = 0, ymax = 0;
  D.forEach(function (s) {{ s.pts.forEach(function (p) {{ xmax = Math.max(xmax, p[0]); ymax = Math.max(ymax, p[1]); }}); }});
  H.forEach(function (h) {{ ymax = Math.max(ymax, h.y); }});
  ymax = Math.ceil(ymax + 0.5);
  var x = function (v) {{ return L + (R - L) * v / xmax; }}, y = function (v) {{ return B - (B - T) * v / ymax; }};
  function el(n, a, t) {{ var e = document.createElementNS(NS, n); for (var k in a) e.setAttribute(k, a[k]); if (t != null) e.textContent = t; svg.appendChild(e); return e; }}
  for (var v = 0; v <= ymax; v += 1) {{
    el("line", {{x1: L, x2: R, y1: y(v), y2: y(v), stroke: "var(--rule)"}});
    el("text", {{x: L - 10, y: y(v) + 4, "text-anchor": "end", fill: "var(--muted)", "font-size": 13, "font-family": "JetBrains Mono, monospace"}}, v);
  }}
  var stepM = xmax > 150e6 ? 50e6 : (xmax > 60e6 ? 20e6 : 10e6);
  for (var t = 0; t <= xmax; t += stepM) el("text", {{x: x(t), y: B + 22, "text-anchor": "middle", fill: "var(--muted)", "font-size": 13, "font-family": "JetBrains Mono, monospace"}}, (t / 1e6) + "M");
  el("text", {{x: (L + R) / 2, y: B + 44, "text-anchor": "middle", fill: "var(--muted)", "font-size": 13}}, "environment steps (4 game ticks each)");
  el("text", {{x: L + 8, y: T + 14, fill: "var(--muted)", "font-size": 13}}, "kills per 1,000-step episode");
  H.forEach(function (h) {{
    el("line", {{x1: L, x2: R, y1: y(h.y), y2: y(h.y), stroke: h.c, "stroke-dasharray": "6 5", "stroke-width": 1.5}});
    el("text", {{x: R - 4, y: y(h.y) - 6, "text-anchor": "end", fill: h.c, "font-size": 12, "font-family": "JetBrains Mono, monospace"}}, h.n);
  }});
  D.forEach(function (s) {{
    el("polyline", {{points: s.pts.map(function (p) {{ return x(p[0]) + "," + y(p[1]); }}).join(" "), fill: "none", stroke: s.c, "stroke-width": 2.2, "stroke-linejoin": "round"}});
  }});
}})();
</script>
"""
open(out, "w").write(html)
print(out, len(html))
