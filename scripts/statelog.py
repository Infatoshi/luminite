#!/usr/bin/env python3
"""Read tick-tape state logs (statelog/state.zst, format LSL1).

The writer is LuminiteStateLog.cs in the oracle harness (strip patch 0078);
its header comment is the format spec. Run with
    uv run --no-project --with zstandard python scripts/statelog.py CMD ...

Commands:
    summary LOG               per-tick record counts and the most-changed keys
    show LOG TICK [--key RE]  field-level changes made by one tick
    events LOG [--channel C]  the events stream (input, combat text, errors)
    rng A B [--context N]     first Main.rand call where two rng.zst traces differ
    diff A B [--max N] [--start T] [--ignore RE] [--follow DONE]
                              first ticks where two logs disagree, by field

LOG is a statelog directory or a state.zst file.
"""

from __future__ import annotations

import argparse
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import time
from collections import Counter

import zstandard

MAGIC = 0x314C534C
OP_TICK, OP_ENTRY, OP_CHUNK, OP_END, OP_TEXT = 1, 2, 3, 4, 5
FLAG_FULL, FLAG_COLD = 1, 2


class Follow(io.RawIOBase):
    """A file another process is still writing. Reads wait for more bytes
    until the file `done` exists, so a diff can run alongside the replay."""

    def __init__(self, path: str, done: str):
        self.path = path
        self.done = done
        self.fh = None

    def readable(self):
        return True

    def readinto(self, b):
        while True:
            finished = os.path.exists(self.done)
            if self.fh is None:
                if os.path.exists(self.path):
                    self.fh = open(self.path, "rb", buffering=0)
                elif finished:
                    return 0
                else:
                    time.sleep(0.01)
                    continue
            n = self.fh.readinto(b)
            if n or finished:
                return n or 0
            time.sleep(0.005)


def open_stream(path: str, follow: str | None = None):
    """The decompressed stream. With the zstd CLI on PATH it decompresses in
    its own process, alongside the parsing here. follow: a file that
    appears once the writer is done; until then wait for more bytes."""
    if os.path.isdir(path) or (follow and not path.endswith(".zst")):
        path = os.path.join(path, "state.zst")
    if follow:
        dctx = zstandard.ZstdDecompressor(max_window_size=1 << 31)
        return io.BufferedReader(dctx.stream_reader(Follow(path, follow), read_size=1 << 20), 1 << 20)
    zstd = shutil.which("zstd")
    if zstd and os.path.isfile(path):
        proc = subprocess.Popen([zstd, "-dcq", "--long=31", path], stdout=subprocess.PIPE,
                                bufsize=0)
        _children.append(proc)
        return io.BufferedReader(proc.stdout, 1 << 20)
    fh = open(path, "rb")
    dctx = zstandard.ZstdDecompressor(max_window_size=1 << 31)
    return io.BufferedReader(dctx.stream_reader(fh, read_size=1 << 20), 1 << 20)


_children: list = []


class Reader:
    """Yields one dict per tick: entries, chunks, texts, end record."""

    def __init__(self, path: str, follow: str | None = None):
        self.f = open_stream(path, follow)
        magic, ver, self.width, self.height, self.chunk, self.tile_bytes, self.cold_period, self.hot_limit = struct.unpack(
            "<IIiiiiii", self.f.read(32))
        if magic != MAGIC or ver != 1:
            raise SystemExit(f"{path}: not an LSL1 v1 stream")

    def _i32(self):
        return struct.unpack("<i", self.f.read(4))[0]

    def _str(self):
        n = self._i32()
        return self.f.read(n).decode("utf-8")

    def _body(self, flags):
        n = self._i32()
        if flags & FLAG_FULL:
            return n, self.f.read(n)
        count = struct.unpack("<I", self.f.read(4))[0]
        ranges = []
        for _ in range(count):
            off, ln = struct.unpack("<II", self.f.read(8))
            ranges.append((off, self.f.read(ln)))
        return n, ranges

    def ticks(self):
        # _i32/_str/_body inlined: this loop is most of a diff's time.
        rd = self.f.read
        i32 = I32.unpack
        u32 = U32.unpack
        u32x2 = U32X2.unpack
        cur = None
        pending_text = []
        while True:
            b = rd(1)
            if not b:
                return
            op = b[0]
            if op == OP_ENTRY:
                key = rd(i32(rd(4))[0]).decode("utf-8")
                flags = rd(1)[0]
                n = i32(rd(4))[0]
                if flags & FLAG_FULL:
                    body = rd(n)
                else:
                    body = []
                    for _ in range(u32(rd(4))[0]):
                        off, ln = u32x2(rd(8))
                        body.append((off, rd(ln)))
                cur["entries"].append((key, flags, n, body))
            elif op == OP_TICK:
                cur = {"tick": self._i32(), "entries": [], "chunks": [], "texts": pending_text}
                pending_text = []
            elif op == OP_CHUNK:
                cx, cy = struct.unpack("<ii", rd(8))
                flags = rd(1)[0]
                n, body = self._body(flags)
                cur["chunks"].append(((cx, cy), flags, n, body))
            elif op == OP_TEXT:
                item = (self._str(), self._str())
                (cur["texts"] if cur is not None else pending_text).append(item)
            elif op == OP_END:
                draws, state, hot, cold, changed = struct.unpack("<qQiii", rd(28))
                cur.update(rand_draws=draws, rand_state=f"{state:016x}", hot=hot, cold=cold, changed=changed)
                yield cur
                cur = None
            else:
                raise SystemExit(f"bad op {op}")


I32 = struct.Struct("<i")
U32 = struct.Struct("<I")
U32X2 = struct.Struct("<II")


def apply(old: bytes | None, flags: int, n: int, body) -> bytes:
    if flags & FLAG_FULL:
        return body
    buf = bytearray(old)
    for off, data in body:
        buf[off:off + len(data)] = data
    return bytes(buf)


# --- value decoding (LuminiteTickCheckpoint WriteValue) ---------------------

class Dec:
    def __init__(self, data: bytes):
        self.d = data
        self.o = 0

    def u8(self):
        v = self.d[self.o]
        self.o += 1
        return v

    def take(self, fmt):
        v = struct.unpack_from(fmt, self.d, self.o)
        self.o += struct.calcsize(fmt)
        return v

    def i32(self):
        return self.take("<i")[0]

    def s(self):
        n = self.i32()
        if n < 0:
            return None
        v = self.d[self.o:self.o + n].decode("utf-8")
        self.o += n
        return v

    def value(self):
        k = self.u8()
        t = self.take
        if k == 0:
            return None
        if k == 1:
            return bool(self.u8())
        if k == 2:
            return t("<b")[0]
        if k == 3:
            return self.u8()
        if k == 4:
            return t("<h")[0]
        if k == 5:
            return t("<H")[0]
        if k == 6:
            return t("<i")[0]
        if k == 7:
            return t("<I")[0]
        if k == 8:
            return t("<q")[0]
        if k == 9:
            return t("<Q")[0]
        if k == 10:
            return t("<f")[0]
        if k == 11:
            return t("<d")[0]
        if k == 12:
            return self.s()
        if k == 13:
            name = self.s()
            return ("enum", name.split(",")[0].split(".")[-1], self.i32())
        if k == 14:
            self.s()
            rank = self.i32()
            dims = [self.i32() for _ in range(rank)]
            total = 1
            for d in dims:
                total *= d
            return [self.value() for _ in range(total)]
        if k in (15, 16, 17):
            self.s()
            return [self.value() for _ in range(self.i32())]
        if k == 18:
            self.s()
            n = self.i32()
            return {"__dict__": [(self.value(), self.value()) for _ in range(n)]}
        if k == 19:
            type_name = self.s()
            n = self.i32()
            obj = {"__type__": type_name}
            for _ in range(n):
                name = self.s()
                obj[name] = self.value()
            return obj
        if k == 20:
            return ("point", *t("<ii"))
        if k == 21:
            return ("point16", *t("<hh"))
        if k == 22:
            return ("rect", *t("<iiii"))
        if k == 23:
            return ("vec2", *t("<ff"))
        if k == 24:
            return ("vec2d", *t("<dd"))
        if k == 25:
            return ("color", *t("<BBBB"))
        if k == 26:
            return self.value()
        if k == 27:
            self.s()
            return (self.value(), self.value())
        if k == 28:
            self.o += 16
            return ("guid",)
        if k == 29:
            return ("datetime", *t("<qi"))
        if k == 30:
            pool, slot = t("<Bi")
            return ("slot", ["npc", "player", "projectile"][pool], slot)
        raise ValueError(f"unknown kind {k} at {self.o - 1}")


def decode(data: bytes):
    return Dec(data).value()


def flatten(v, path, out):
    if isinstance(v, dict):
        if "__dict__" in v:
            for i, (k, val) in enumerate(v["__dict__"]):
                flatten(val, f"{path}{{{fmt(k)}}}", out)
            out[path + ".count"] = len(v["__dict__"])
            return
        for k, val in v.items():
            if k != "__type__":
                flatten(val, f"{path}.{k}", out)
        return
    if isinstance(v, list):
        out[path + ".count"] = len(v)
        for i, val in enumerate(v):
            flatten(val, f"{path}[{i}]", out)
        return
    out[path] = v


def fmt(v):
    if isinstance(v, float):
        return repr(v)
    if isinstance(v, tuple):
        return f"{v[0]}({', '.join(fmt(x) for x in v[1:])})"
    return repr(v)


def field_diff(key: str, old: bytes | None, new: bytes, limit: int = 40):
    """Lines 'path: old -> new' for one entry."""
    a, b = {}, {}
    if old is not None:
        try:
            flatten(decode(old), key, a)
        except Exception as e:  # noqa: BLE001
            return [f"{key}: undecodable old value ({e})"]
    try:
        flatten(decode(new), key, b)
    except Exception as e:  # noqa: BLE001
        return [f"{key}: undecodable new value ({e})"]
    lines = []
    for p in b:
        if p not in a:
            if old is not None:
                lines.append(f"{p}: (absent) -> {fmt(b[p])}")
        elif a[p] != b[p] and not (a[p] != a[p] and b[p] != b[p]):
            lines.append(f"{p}: {fmt(a[p])} -> {fmt(b[p])}")
    for p in a:
        if p not in b:
            lines.append(f"{p}: {fmt(a[p])} -> (absent)")
    if len(lines) > limit:
        lines = lines[:limit] + [f"... {len(lines) - limit} more"]
    return lines


# --- commands ---------------------------------------------------------------

def cmd_summary(args):
    r = Reader(args.log)
    counts = Counter()
    cold_counts = Counter()
    print(f"world {r.width}x{r.height} chunk {r.chunk} cold_period {r.cold_period} hot_limit {r.hot_limit}")
    print("tick  entries  chunks  hot  cold  bytes  draws")
    for t in r.ticks():
        nbytes = 0
        for key, flags, n, body in t["entries"]:
            if t["tick"] > 0:
                counts[key] += 1
                if flags & FLAG_COLD:
                    cold_counts[key] += 1
            nbytes += n if flags & FLAG_FULL else sum(len(d) + 8 for _, d in body)
        for _, flags, n, body in t["chunks"]:
            nbytes += n if flags & FLAG_FULL else sum(len(d) + 8 for _, d in body)
        if t["tick"] <= args.rows or t["tick"] % args.every == 0:
            print(f"{t['tick']:4d} {len(t['entries']):8d} {len(t['chunks']):7d} {t['hot']:4d} {t['cold']:5d} {nbytes:7d} {t['rand_draws']:6d}")
    print("\nmost-changed keys after tick 0:")
    for key, c in counts.most_common(args.top):
        print(f"  {c:6d}  {key}" + (f"  (cold refreshes {cold_counts[key]})" if cold_counts[key] else ""))


def cmd_show(args):
    r = Reader(args.log)
    state = {}
    pat = re.compile(args.key) if args.key else None
    for t in r.ticks():
        if t["tick"] < args.tick:
            for key, flags, n, body in t["entries"]:
                state[key] = apply(state.get(key), flags, n, body)
            continue
        print(f"tick {t['tick']}: {len(t['entries'])} entries, {len(t['chunks'])} chunks, rand draws {t['rand_draws']} state {t['rand_state']}")
        for ch, txt in t["texts"]:
            print(f"  [{ch}] {txt}")
        for key, flags, n, body in t["entries"]:
            new = apply(state.get(key), flags, n, body)
            if pat is None or pat.search(key):
                tag = " (cold refresh)" if flags & FLAG_COLD else ""
                for line in field_diff(key, state.get(key) if t["tick"] > 0 else None, new, args.limit):
                    print(f"  {line}{tag}")
            state[key] = new
        for (cx, cy), flags, n, body in t["chunks"]:
            if flags & FLAG_FULL:
                continue
            for off, data in body:
                first = off // r.tile_bytes
                last = (off + len(data) - 1) // r.tile_bytes
                for ti in range(first, last + 1):
                    ch = min(r.chunk, r.height - cy * r.chunk)
                    x = cx * r.chunk + ti // ch
                    y = cy * r.chunk + ti % ch
                    print(f"  tile ({x},{y}) changed")
        return


def cmd_events(args):
    path = args.log
    if os.path.isdir(path):
        path = os.path.join(path, "events.zst")
    dctx = zstandard.ZstdDecompressor()
    with open(path, "rb") as fh, dctx.stream_reader(fh) as rd:
        for line in io.TextIOWrapper(rd, encoding="utf-8"):
            if args.channel and line.split("\t", 2)[1] != args.channel:
                continue
            sys.stdout.write(line)


class Observed:
    """Which keys a reference log re-encoded at a tick (LuminiteStateLog
    rules). A cold key's value in the reference is only current on ticks
    where it was re-encoded; comparing it elsewhere would report the
    reference's stale copy as a divergence."""

    HOT_POOLS = ("co:Main.npc[", "co:Main.item[", "co:Main.projectile[", "co:Main.player[",
                 "co:Main.dust[", "co:Main.gore[")

    def __init__(self, reader: Reader):
        self.period = reader.cold_period
        self.hot_limit = reader.hot_limit
        self.index = {}
        self.small = set()
        self.live = {}

    def exact(self):
        return self.period <= 1

    def first_tick(self, entries):
        keys = sorted(k for k, _, _, _ in entries)
        self.index = {k: i for i, k in enumerate(keys)}
        for key, flags, n, body in entries:
            sec = key[:2]
            if sec in ("wg", "co", "wk", "rn") and not key.endswith("#") and "[" not in key and n <= self.hot_limit:
                self.small.add(key)

    _memo: dict = {}

    @classmethod
    def _decoded(cls, raw, what):
        """active/count of one encoded value, memoized by its bytes (the
        same liquid counter is asked about for every pending slot)."""
        k = (what, raw)
        v = cls._memo.get(k)
        if v is not None:
            return v
        if len(cls._memo) > 4096:
            cls._memo.clear()
        try:
            d = decode(raw)
        except Exception:  # noqa: BLE001
            d = None
        if what == "active":
            v = isinstance(d, dict) and d.get("active") is True
        else:
            v = 0 if d is None else d
        cls._memo[k] = v
        return v

    @classmethod
    def active(cls, raw):
        if raw is None:
            return False
        return cls._decoded(raw, "active")

    @classmethod
    def count(cls, state, key):
        raw = state.get(key)
        return cls._decoded(raw, "count") if raw is not None else 0

    def checked(self, key, tick, touched, state, prev_state):
        if self.exact() or key in touched or key in self.small:
            return True
        idx = self.index.get(key)
        if idx is not None and idx % self.period == tick % self.period:
            return True
        if key.startswith(self.HOT_POOLS):
            return self.active(state.get(key)) or self.active(prev_state.get(key, state.get(key)))
        for pool, counter in (("wk:Main.liquid[", "wk:Liquid.numLiquid"),
                              ("wk:Main.liquidBuffer[", "wk:LiquidBuffer.numLiquidBuffer")):
            if key.startswith(pool):
                i = int(key[len(pool):-1])
                return i < self.count(state, counter) or i < self.count(prev_state, counter)
        return False


def cmd_diff(args):
    """A is the reference (normally the oracle). Keys are compared on ticks
    where A re-encoded them; a difference first seen on a key A had not
    re-encoded waits until A does."""
    ra, rb = Reader(args.a), Reader(args.b, args.follow)
    obs = Observed(ra)
    sa, sb = {}, {}
    ca, cb = {}, {}
    pending = set()
    shown = 0
    ign = re.compile(args.ignore) if args.ignore else None
    def aligned():
        """Pairs of A and B ticks. A B log that starts later (a tick_tape
        resume from a snapshot at tick N: its first capture is the whole
        state after tick N) has A's earlier ticks applied first."""
        ia, ib = ra.ticks(), rb.ticks()
        for tb in ib:
            for ta in ia:
                if ta["tick"] == tb["tick"]:
                    yield ta, tb
                    break
                if ta["tick"] > tb["tick"]:
                    raise SystemExit(f"tick numbering differs: {ta['tick']} vs {tb['tick']}")
                if ta["tick"] == 0:
                    obs.first_tick(ta["entries"])
                for key, flags, n, body in ta["entries"]:
                    sa[key] = apply(sa.get(key), flags, n, body)
                for c, flags, n, body in ta["chunks"]:
                    ca[c] = apply(ca.get(c), flags, n, body)
            else:
                return

    for ta, tb in aligned():
        if ta["tick"] == 0:
            obs.first_tick(ta["entries"])
        touched_a = set()
        prev_a = {}
        for key, flags, n, body in ta["entries"]:
            prev_a[key] = sa.get(key)
            sa[key] = apply(sa.get(key), flags, n, body)
            touched_a.add(key)
        touched = set(touched_a)
        for key, flags, n, body in tb["entries"]:
            sb[key] = apply(sb.get(key), flags, n, body)
            touched.add(key)
        tchunks = set()
        for cs, t in ((ca, ta), (cb, tb)):
            for c, flags, n, body in t["chunks"]:
                cs[c] = apply(cs.get(c), flags, n, body)
                tchunks.add(c)
        if ta["tick"] < args.start:
            continue
        bad = []
        for k in sorted(touched | pending):
            if ign and ign.search(k):
                continue
            if sa.get(k) == sb.get(k):
                pending.discard(k)
                continue
            if obs.checked(k, ta["tick"], touched_a, sa, prev_a):
                bad.append(k)
                pending.discard(k)
            else:
                pending.add(k)
        badc = sorted(c for c in tchunks if ca.get(c) != cb.get(c))
        rng = (ta["rand_draws"], ta["rand_state"]) != (tb["rand_draws"], tb["rand_state"])
        if not bad and not badc and not rng:
            continue
        print(f"tick {ta['tick']}: {len(bad)} entries and {len(badc)} chunks differ"
              + (f"; rand draws {ta['rand_draws']} vs {tb['rand_draws']}, state {ta['rand_state']} vs {tb['rand_state']}" if rng else ""))
        for key in bad[:args.keys]:
            a, b = sa.get(key), sb.get(key)
            if a is None or b is None:
                print(f"  {key}: present only in {'B' if a is None else 'A'}")
                continue
            for line in field_diff(key, a, b, args.limit):
                print(f"  {line}")
        if len(bad) > args.keys:
            print(f"  ... {len(bad) - args.keys} more entries")
        for c in badc[:8]:
            print(f"  tile chunk {c} differs")
        shown += 1
        if shown >= args.max:
            return 1
    if pending and not shown:
        print(f"no observed divergence; {len(pending)} keys differ only where A had not re-encoded them "
              f"(e.g. {sorted(pending)[:3]})")
    if not shown:
        print("no divergence")
    return 1 if shown else 0


def rng_lines(path, name="rng.zst"):
    if os.path.isdir(path):
        path = os.path.join(path, name)
    dctx = zstandard.ZstdDecompressor()
    with open(path, "rb") as fh, dctx.stream_reader(fh) as rd:
        for line in io.TextIOWrapper(rd, encoding="utf-8"):
            yield line.rstrip("\n").split("\t")


def site_line(site: str) -> str:
    """'Player.cs:19439 Player.X' (oracle) and '19439' (port) -> '19439'."""
    head = site.split(" ", 1)[0]
    return head.rsplit(":", 1)[-1]


def cmd_rng(args):
    """Walk both traces call by call; print the first call whose op, args or
    result differ, with context from both sides. A call that agrees except
    for its source line is counted, not failed: the oracle's stack frames
    lose JIT-inlined helpers and then report the caller's line (for example
    WorldGen.UpdateWorld 53141 where the port says 53267)."""
    a_hist, b_hist = [], []
    site_only = Counter()
    name = "rng-gen.zst" if args.gen else "rng.zst"
    for n, (a, b) in enumerate(zip(rng_lines(args.a, name), rng_lines(args.b, name))):
        a_hist = (a_hist + [a])[-args.context:]
        b_hist = (b_hist + [b])[-args.context:]
        if a[:6] != b[:6]:
            print(f"first difference at trace line {n} (tick {a[0]} call {a[1]} vs tick {b[0]} call {b[1]})")
            print("  A (reference):")
            for row in a_hist:
                print("    " + "  ".join(row))
            print("  B:")
            for row in b_hist:
                print("    " + "  ".join(row))
            return 1
        if len(a) > 6 and len(b) > 6 and site_line(a[6]) != site_line(b[6]):
            site_only[(a[6], b[6])] += 1
    print("rng traces agree on the common prefix")
    if site_only:
        top = ", ".join(f"{x} vs {y} ({c})" for (x, y), c in site_only.most_common(4))
        print(f"  {sum(site_only.values())} calls agree in value but not site label: {top}")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("summary")
    p.add_argument("log")
    p.add_argument("--rows", type=int, default=8)
    p.add_argument("--every", type=int, default=64)
    p.add_argument("--top", type=int, default=25)
    p = sub.add_parser("show")
    p.add_argument("log")
    p.add_argument("tick", type=int)
    p.add_argument("--key")
    p.add_argument("--limit", type=int, default=40)
    p = sub.add_parser("events")
    p.add_argument("log")
    p.add_argument("--channel")
    p = sub.add_parser("rng")
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--context", type=int, default=6)
    p.add_argument("--gen", action="store_true", help="compare rng-gen.zst (WorldGen.genRand)")
    p = sub.add_parser("diff")
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--max", type=int, default=1)
    p.add_argument("--start", type=int, default=0, help="first tick to compare")
    p.add_argument("--ignore", help="regex of keys to skip")
    p.add_argument("--keys", type=int, default=12)
    p.add_argument("--limit", type=int, default=20)
    p.add_argument("--follow", metavar="DONE",
                   help="B is still being written; read until the file DONE exists")
    args = ap.parse_args()
    rc = {"summary": cmd_summary, "show": cmd_show, "events": cmd_events, "diff": cmd_diff,
          "rng": cmd_rng}[args.cmd](args)
    sys.exit(rc or 0)


if __name__ == "__main__":
    main()
