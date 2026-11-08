#!/usr/bin/env python3
"""gap-probe.py: bulk gap finder. Runs the PORT on one probe per ID (every NPC
type, item, projectile type, buff) from a single oracle base scenario, stops
at the first fail-closed site (UNIMPLEMENTED), and clusters the sites into a
worklist. No oracle recording per ID: tick_tape's probe keys (tests/tick_tape.c
probe / probe.npc / probe.item / probe.projectile / probe.buff) mutate the
restored sim before tick 1 and run a synthesized tape with no oracle records
(so nothing is compared; only the port's own stops are found).

Base: an hv-batch scenario (player at 34136,6960, a zombie 16 tiles right,
item 674 in slot 0, life 500), the oracle checkpoint every probe starts from.
Templates:
  npc         probe.npc = TYPE (spawned 160 px right of the player), idle, 600 ticks
  item        probe.item = TYPE in slot 0, select and hold use at the zombie, 300 ticks
  projectile  probe.projectile = TYPE (player-owned, at the player), idle, 300 ticks
  buff        probe.buff = TYPE for 300 ticks, idle, 300 ticks
  tile        probe.tile = TYPE placed (forced) beside the player, mined with a
              Solar Flare Pickaxe (2786) held on it, 300 ticks
  wall        probe.wall = TYPE placed beside the player, hammered with a Solar
              Flare Hamaxe (3522), 300 ticks
  rclick      probe.tile = TYPE placed beside the player and right-clicked
              (TileInteractionsUse) at ticks 2, 62, 122 and 182, 300 ticks;
              --tiles-from RESULTS.tsv limits it to the tile types whose
              placement ran in an earlier tile set
  water / lava / honey
              probe.item = TYPE used as for item, with the liquid poured into
              the empty tiles of a 13 x 6 box around the player (probe.liquid)
  mounted     probe.item = TYPE used as for item while on mount MOUNT (default
              3, Slime; probe.mount)
  fight       probe.npc = TYPE against the base player holding item 674 (True
              Excalibur) with use held, aimed at the NPC every tick
              (probe.aim), 600 ticks
--class picks a subset (e.g. --class tile,wall); the default is the first six
classes. --out keeps sets apart.
IDs that an existing scenario already sets (scen/*/scenario.conf inventory,
loadout, spawn.npc, spawn.projectile, player.buff) are skipped unless --all.

  gap-probe.py gen   OUT [--all]      tapes and batch lists under OUT
  gap-probe.py run   OUT [--jobs N]   tick_tape --batch per list through slot.sh
  gap-probe.py report OUT             OUT/worklist.tsv and OUT/results.tsv
Runs on the 4-GPU box. TICK_TAPE (default the client-world lane's build) must know
the probe keys.
"""
import argparse
import collections
import glob
import json
import os
import re
import subprocess
import sys
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), ".."))

D = LUMINITE_ROOT + "/out/cs/statelog-dev"
HERE = os.path.dirname(os.path.abspath(__file__))
BASE = D + "/scen/hv-shoot-674/scenario"
TX, TY = 34400, 6980
COUNTS = {"npc": 688, "item": 5456, "projectile": 1022, "buff": 355, "tile": 693, "wall": 347}
TICKS = {"npc": 600, "item": 300, "projectile": 300, "buff": 300, "tile": 300, "wall": 300}
KEY = {"npc": "probe.npc", "item": "probe.item", "projectile": "probe.projectile", "buff": "probe.buff",
       "tile": "probe.tile", "wall": "probe.wall"}
# Third set: (ID class, tape, extra --set values, ticks).
EXTRA = {"rclick": ("tile", "rclick", [], 300),
         "water": ("item", "use", ["probe.liquid=0"], 300),
         "lava": ("item", "use", ["probe.liquid=1"], 300),
         "honey": ("item", "use", ["probe.liquid=2"], 300),
         "mounted": ("item", "use", ["probe.mount={mount}"], 300),
         "fight": ("npc", "use", ["probe.aim=1"], 600)}
# The probed tile sits at tile (2137, 437) and the wall at (2137, 435): 3 tiles
# right of the base player's centre, on its feet row / 2 rows up.
MINE = {"tile": (2137 * 16 + 8, 437 * 16 + 8), "wall": (2137 * 16 + 8, 435 * 16 + 8)}


def covered():
    cov = {k: set() for k in COUNTS}
    for conf in glob.glob(D + "/scen/*/scenario.conf"):
        for line in open(conf, errors="replace"):
            k, _, v = line.partition(" = ")
            v = v.strip()
            if k == "inventory":
                for e in v.split(";"):
                    m = re.match(r"(\d+)", e)
                    if m:
                        cov["item"].add(int(m.group(1)))
            elif k == "loadout":
                for e in v.split(","):
                    if e.strip().isdigit():
                        cov["item"].add(int(e))
            elif k == "spawn.npc":
                for e in v.split(";"):
                    m = re.match(r"(\d+)@", e)
                    if m:
                        cov["npc"].add(int(m.group(1)))
            elif k == "spawn.projectile":
                for e in v.split(";"):
                    m = re.match(r"(\d+)@", e)
                    if m:
                        cov["projectile"].add(int(m.group(1)))
            elif k == "player.buff":
                for e in v.split(";"):
                    m = re.match(r"(\d+),", e)
                    if m:
                        cov["buff"].add(int(m.group(1)))
    return cov


def gen(a):
    out = a.out
    os.makedirs(out + "/tapes", exist_ok=True)
    idle = out + "/tapes/idle.tape"
    use = out + "/tapes/use.tape"
    open(idle, "w").write(f"# gap-probe idle\n0, , {TX}, {TY}, 0, 0, 0\n")
    open(use, "w").write(f"# gap-probe item use (hv-batch)\n0, hotbar1, {TX}, {TY}, 0, 0, 0\n2, use, {TX}, {TY}, 0, 0, 0\n")
    for cls, (mx, my) in MINE.items():
        open(f"{out}/tapes/mine-{cls}.tape", "w").write(
            f"# gap-probe mine {cls}\n0, hotbar1, {mx}, {my}, 0, 0, 0\n2, use, {mx}, {my}, 0, 0, 0\n")
    tx, ty = MINE["tile"]
    open(f"{out}/tapes/rclick.tape", "w").write(
        f"# gap-probe right-click the probed tile\n0, , {tx}, {ty}, 0, 0, 0\n"
        + "".join(f"{k}, , {tx}, {ty}, 0, 1, 0\n{k + 1}, , {tx}, {ty}, 0, 0, 0\n" for k in (2, 62, 122, 182)))
    cov = covered() if not a.all else {k: set() for k in COUNTS}
    cov.setdefault("tile", set()); cov.setdefault("wall", set())
    classes = a.classes.split(",") if a.classes else list(COUNTS)
    only_tiles = None
    if a.tiles_from:
        only_tiles = {int(l.split("\t")[0].split("-")[1]) for l in open(a.tiles_from)
                      if l.startswith("tile-") and l.split("\t")[1] == "runs"}
    lists = collections.defaultdict(list)
    n = 0
    for cls, cnt in COUNTS.items():
        if cls not in classes:
            continue
        for i in range(0 if cls == "tile" else 1, cnt):
            if i in cov[cls]:
                continue
            name = f"{cls}-{i}"
            td = f"{out}/probes/{name}"
            os.makedirs(td, exist_ok=True)
            t = TICKS[cls]
            tape = use if cls == "item" else f"{out}/tapes/mine-{cls}.tape" if cls in MINE else idle
            recs = ",".join(f'{{"tick":{k}}}' for k in range(1, t + 1))
            open(td + "/tape.json", "w").write(
                f'{{"operation":"probe","ticks":{t},"digest_every":0,"checkpoint_every":0,'
                f'"input":"{BASE}","tape":"{tape}","records":[{recs}]}}')
            open(td + "/c.conf", "w").write(f"tape = {td}\n")
            args = ["--conf", f"{td}/c.conf", "--set", "player_update=full", "--set", "probe=1",
                    "--set", f"{KEY[cls]}={i}", "--set", "keep_going=1"]
            lists[n // a.chunk].append(name + "\t" + "\t".join(args))
            n += 1
    for cls, (idc, tname, sets, t) in EXTRA.items():
        if cls not in classes:
            continue
        for i in range(0 if idc == "tile" else 1, COUNTS[idc]):
            if idc == "tile" and only_tiles is not None and i not in only_tiles:
                continue
            name = f"{cls}-{i}"
            td = f"{out}/probes/{name}"
            os.makedirs(td, exist_ok=True)
            recs = ",".join(f'{{"tick":{k}}}' for k in range(1, t + 1))
            open(td + "/tape.json", "w").write(
                f'{{"operation":"probe","ticks":{t},"digest_every":0,"checkpoint_every":0,'
                f'"input":"{BASE}","tape":"{out}/tapes/{tname}.tape","records":[{recs}]}}')
            open(td + "/c.conf", "w").write(f"tape = {td}\n")
            args = ["--conf", f"{td}/c.conf", "--set", "player_update=full", "--set", "probe=1",
                    "--set", f"{KEY[idc]}={i}", "--set", "keep_going=1"]
            for sv in sets:
                args += ["--set", sv.format(mount=a.mount)]
            lists[n // a.chunk].append(name + "\t" + "\t".join(args))
            n += 1
    os.makedirs(out + "/batch", exist_ok=True)
    for k, lines in lists.items():
        open(f"{out}/batch/{k}.list", "w").write("".join("\t".join(l.split("\t")[1:]).join(["\t", "\n"]) for l in lines))
        open(f"{out}/batch/{k}.names", "w").write("".join(l.split("\t")[0] + "\n" for l in lines))
    skipped = {k: len(v & set(range(1, COUNTS[k]))) for k, v in cov.items() if k in classes}
    if only_tiles is not None:
        skipped["rclick"] = f"limited to {len(only_tiles)} placeable tiles"
    print(f"{n} probes in {len(lists)} batches; skipped as covered: {skipped}")


def run(a):
    tt = os.environ.get("TICK_TAPE", _os.path.expanduser("~/dev/luminite-lanes/client-world/out/hellstone/tick_tape"))
    lists = sorted(glob.glob(a.out + "/batch/*.list"))
    procs = []
    pending = list(lists)
    while pending or procs:
        while pending and len(procs) < a.jobs:
            l = pending.pop(0)
            o = open(l[:-5] + ".out", "w")
            procs.append(subprocess.Popen([D + "/slot.sh", tt, "--batch", l], stdout=o, stderr=subprocess.STDOUT))
        procs[0].wait()
        procs = [p for p in procs if p.poll() is None]
    print("run done")


CITE = re.compile(r"\b([A-Z][A-Za-z_]*\.cs)[: ](\d+)")


def anchors():
    rows = []
    for line in open(os.path.join(HERE, "..", "docs", "subsystems.tsv")):
        if line.startswith("#") or line.startswith("area\t"):
            continue
        f = line.rstrip("\n").split("\t")
        if len(f) < 7:
            continue
        for m in re.finditer(r"([A-Za-z_.]+\.cs):(\d+)-(\d+)", f[6]):
            rows.append((m.group(1), int(m.group(2)), int(m.group(3)), f[0], f[1]))
    return rows


def report(a):
    res = []
    for outp in sorted(glob.glob(a.out + "/batch/*.out")):
        names = open(outp[:-4] + ".names").read().split()
        cur = None
        buf = []
        for line in open(outp, errors="replace"):
            m = re.match(r"BATCH-BEGIN (\d+)", line)
            if m:
                cur, buf = int(m.group(1)), []
                continue
            m = re.match(r"BATCH-END (-?\d+) (\d+)", line)
            if m and cur is not None:
                name = names[cur - 1]
                stop = next((b for b in buf if b.startswith("UNIMPLEMENTED")), None)
                fail = next((b for b in buf if b.startswith("FAIL")), None)
                if stop:
                    res.append((name, "unimplemented", stop.strip()))
                elif fail:
                    res.append((name, "fail", fail.strip()))
                elif any(b.startswith("PASS") for b in buf):
                    res.append((name, "runs", ""))
                else:
                    res.append((name, "error", (buf[-1].strip() if buf else f"rc={m.group(1)}")))
                cur = None
                continue
            if cur is not None:
                buf.append(line)
    with open(a.out + "/results.tsv", "w") as f:
        f.write("probe\tresult\tfirst stop\n")
        for r in res:
            f.write("\t".join(r) + "\n")
    anc = anchors()
    clusters = collections.defaultdict(list)
    for name, kind, msg in res:
        if kind not in ("unimplemented", "fail", "error"):
            continue
        body = re.sub(r"^(UNIMPLEMENTED|FAIL) tick=\d+ ", "", msg)
        m = CITE.search(body)
        key = f"{m.group(1)}:{m.group(2)}" if m else re.sub(r"\d+", "#", body)[:120]
        clusters[(kind, key)].append((name, body))
    rows = []
    for (kind, key), items in clusters.items():
        sub = area = ""
        m = re.match(r"([A-Za-z_.]+\.cs):(\d+)$", key)
        if m:
            for fn, lo, hi, ar, sb in anc:
                if fn == m.group(1) and lo <= int(m.group(2)) <= hi:
                    area, sub = ar, sb
                    break
        cls = collections.Counter(n.split("-")[0] for n, _ in items)
        rows.append((len(items), kind, key, area, sub, " ".join(f"{c}:{k}" for c, k in cls.most_common()),
                     " ".join(n for n, _ in items[:6]), items[0][1][:160]))
    rows.sort(key=lambda r: (-r[0], r[2]))
    with open(a.out + "/worklist.tsv", "w") as f:
        f.write("count\tkind\tsite\tarea\tsubsystem\tby_class\texamples\tfirst_message\n")
        for r in rows:
            f.write("\t".join(str(x) for x in r) + "\n")
    tot = collections.Counter(k for _, k, _ in res)
    print(f"{len(res)} probes: {dict(tot)}; {len(rows)} clusters -> {a.out}/worklist.tsv")


def main():
    ap = argparse.ArgumentParser()
    sp = ap.add_subparsers(dest="cmd", required=True)
    g = sp.add_parser("gen"); g.add_argument("out"); g.add_argument("--all", action="store_true"); g.add_argument("--chunk", type=int, default=150); g.add_argument("--class", dest="classes", default="")
    g.add_argument("--tiles-from", default=""); g.add_argument("--mount", type=int, default=3)
    r = sp.add_parser("run"); r.add_argument("out"); r.add_argument("--jobs", type=int, default=12)
    p = sp.add_parser("report"); p.add_argument("out")
    a = ap.parse_args()
    {"gen": gen, "run": run, "report": report}[a.cmd](a)


if __name__ == "__main__":
    main()
