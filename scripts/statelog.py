#!/usr/bin/env python3
"""Read tick-tape state logs (statelog/state.zst, format LSL1).

The writer is LuminiteStateLog.cs in the oracle harness (strip patch 0078);
its header comment is the format spec. Run with
    uv run --no-project --with zstandard python scripts/statelog.py CMD ...

Commands:
    summary LOG               per-tick record counts and the most-changed keys
    show LOG TICK[-LAST] [--key RE]
                              field-level changes made by one tick (or each
                              tick of a range, in one process)
    index LOG... [--jobs N]   build the seek index (once per log)
    events LOG [--channel C]  the events stream (input, combat text, errors)
    rng A B [--context N]     first Main.rand call where two rng.zst traces differ
    diff A B [--max N] [--start T] [--ignore RE] [--follow DONE]
                              first ticks where two logs disagree, by field

LOG is a statelog directory or a state.zst file.

Seek index: state.idx/ next to state.zst, built by one pass over the log
(`index`, or the first show/diff --start/summary that needs it). It holds
the stream cut into independent zstd segments of about 16 MB decompressed,
the full key and tile-chunk state every 256 MB and the keys changed since
then before every other segment, and the per-tick summary rows. show/diff --start then load
the nearest snapshot and parse at most one stretch: any tick of the 30-day
log in about 1.5-2 s (the 30-day log: 12 min to index, 3.8 GB of index
next to a 1.8 GB state.zst). The index is rebuilt when state.zst's size or
mtime changes.
"""

from __future__ import annotations

import argparse
import bisect
import io
import json
import os
import pickle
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


BLOCK = 1 << 24
SEG_BYTES = int(os.environ.get("STATELOG_SEG_BYTES", 16 << 20))
SNAP_BYTES = int(os.environ.get("STATELOG_SNAP_BYTES", 256 << 20))
INDEX_VERSION = 2


class _Buf:
    """Decompressed bytes parsed in place. keep: an absolute stream offset
    whose bytes must stay (the open index segment)."""

    def __init__(self, f, data=b""):
        self.f = f
        self.d = data
        self.p = 0
        self.base = 0
        self.keep = None

    def more(self):
        """Append at least one block; False at the end of the stream."""
        blk = self.f.read(BLOCK) if self.f is not None else b""
        if not blk:
            return False
        cut = self.p if self.keep is None else min(self.p, self.keep - self.base)
        self.d = self.d[cut:] + blk
        self.base += cut
        self.p -= cut
        return True


def _record(d, p):
    """One record at p: (op, payload, end). Raises IndexError/struct.error
    or returns end > len(d) when the record is not all in d."""
    i32 = I32.unpack_from
    op = d[p]
    p += 1
    if op == OP_ENTRY:
        kl = i32(d, p)[0]
        p += 4
        key = d[p:p + kl].decode("utf-8")
        p += kl
        flags = d[p]
        n = i32(d, p + 1)[0]
        p += 5
        if flags & FLAG_FULL:
            body = d[p:p + n]
            p += n
        else:
            cnt = U32.unpack_from(d, p)[0]
            p += 4
            body = []
            u2 = U32X2.unpack_from
            for _ in range(cnt):
                off, ln = u2(d, p)
                p += 8
                body.append((off, d[p:p + ln]))
                p += ln
        return op, (key, flags, n, body), p
    if op == OP_TICK:
        return op, i32(d, p)[0], p + 4
    if op == OP_CHUNK:
        cx, cy = struct.unpack_from("<ii", d, p)
        flags = d[p + 8]
        n = i32(d, p + 9)[0]
        p += 13
        if flags & FLAG_FULL:
            body = d[p:p + n]
            p += n
        else:
            cnt = U32.unpack_from(d, p)[0]
            p += 4
            body = []
            for _ in range(cnt):
                off, ln = U32X2.unpack_from(d, p)
                p += 8
                body.append((off, d[p:p + ln]))
                p += ln
        return op, ((cx, cy), flags, n, body), p
    if op == OP_TEXT:
        out = []
        for _ in range(2):
            ln = i32(d, p)[0]
            p += 4
            out.append(d[p:p + ln].decode("utf-8"))
            p += ln
        return op, tuple(out), p
    if op == OP_END:
        return op, END.unpack_from(d, p), p + 28
    raise SystemExit(f"bad op {op}")


def _ticks(buf, ends=None):
    """One dict per tick: entries, chunks, texts, end record. ends: a list
    that gets the absolute stream offset after each tick's end record."""
    cur = None
    pending_text = []
    while True:
        d, p = buf.d, buf.p
        try:
            op, val, q = _record(d, p)
            if q > len(d):
                raise IndexError
        except (IndexError, struct.error):
            if buf.more():
                continue
            if p >= len(d):
                return
            raise SystemExit("truncated state log")
        buf.p = q
        if op == OP_ENTRY:
            cur["entries"].append(val)
        elif op == OP_TICK:
            cur = {"tick": val, "entries": [], "chunks": [], "texts": pending_text}
            pending_text = []
        elif op == OP_CHUNK:
            cur["chunks"].append(val)
        elif op == OP_TEXT:
            (cur["texts"] if cur is not None else pending_text).append(val)
        else:
            draws, state, hot, cold, changed = val
            cur.update(rand_draws=draws, rand_state=f"{state:016x}", hot=hot, cold=cold, changed=changed)
            if ends is not None:
                ends.append(buf.base + q)
            yield cur
            cur = None


def _state_path(path):
    return os.path.join(path, "state.zst") if os.path.isdir(path) else path


def _index_dir(path):
    return _state_path(path) + ".idx" if not os.path.isdir(path) else os.path.join(path, "state.idx")


def load_index(path):
    """The index meta, or None when missing or stale."""
    src = _state_path(path)
    try:
        meta = json.load(open(os.path.join(_index_dir(path), "meta.json")))
        st = os.stat(src)
    except (OSError, ValueError):
        return None
    if (meta.get("version") != INDEX_VERSION or meta["src_size"] != st.st_size
            or meta["src_mtime_ns"] != st.st_mtime_ns):
        return None
    return meta


def _zc():
    return zstandard.ZstdCompressor(level=3, threads=4)


def build_index(path, quiet=False):
    """One pass: cut the stream into segments, snapshot the state before
    every SNAP_BYTES stretch, record the summary rows. Written to a temp
    dir and renamed, so a concurrent reader never sees half an index."""
    src = _state_path(path)
    st = os.stat(src)
    final = _index_dir(path)
    tmp = f"{final}.tmp{os.getpid()}"
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    if not quiet:
        print(f"statelog: indexing {src} (one pass, once per log)", file=sys.stderr)
    t0 = time.time()
    f = open_stream(src)
    header = f.read(32)
    buf = _Buf(f)
    buf.keep = 0
    zc = _zc()
    state, chunks = {}, {}
    segs = []
    stats = bytearray()
    counts, cold_counts = Counter(), Counter()
    ends = []
    seg_start, seg_first, since_snap = 0, None, SNAP_BYTES
    dirty, dirty_c = set(), set()
    snaps = [[0, 0]]
    full_k = 0
    tick0_keys = None
    for t in _ticks(buf, ends):
        tick = t["tick"]
        if seg_first is None:
            seg_first = tick
        nbytes = 0
        dirty.update(e[0] for e in t["entries"])
        dirty_c.update(c[0] for c in t["chunks"])
        for key, flags, n, body in t["entries"]:
            if flags & FLAG_FULL:
                state[key] = bytearray(body)
                nbytes += n
            else:
                v = state[key]
                for off, data in body:
                    v[off:off + len(data)] = data
                nbytes += sum(len(d) + 8 for _, d in body)
            if tick > 0:
                counts[key] += 1
                if flags & FLAG_COLD:
                    cold_counts[key] += 1
        for c, flags, n, body in t["chunks"]:
            if flags & FLAG_FULL:
                chunks[c] = bytearray(body)
                nbytes += n
            else:
                v = chunks[c]
                for off, data in body:
                    v[off:off + len(data)] = data
                nbytes += sum(len(d) + 8 for _, d in body)
        if tick0_keys is None:
            tick0_keys = [(k, n) for k, _, n, _ in t["entries"]]
        stats += STAT.pack(tick, len(t["entries"]), len(t["chunks"]), t["hot"], t["cold"], nbytes, t["rand_draws"])
        end = ends.pop()
        if end - seg_start >= SEG_BYTES or tick == 0:
            k = len(segs)
            with open(os.path.join(tmp, f"seg-{k:06d}.zst"), "wb") as out:
                out.write(zc.compress(buf.d[seg_start - buf.base:end - buf.base]))
            since_snap += end - seg_start
            segs.append([seg_first, tick, 0])
            seg_start, seg_first = end, None
            buf.keep = end
            # The state before segment k + 1: a full snapshot every
            # SNAP_BYTES, else the keys and chunks changed since the last
            # full one (load the full one, then this).
            if since_snap >= SNAP_BYTES:
                keys, cks = state.keys(), chunks.keys()
                since_snap = 0
                full_k = k + 1
            else:
                keys, cks = dirty, dirty_c
            snap = ({x: bytes(state[x]) for x in keys}, {c: bytes(chunks[c]) for c in cks})
            with open(os.path.join(tmp, f"snap-{k + 1:06d}.pkl.zst"), "wb") as out:
                out.write(zc.compress(pickle.dumps(snap, protocol=5)))
            del snap
            if full_k == k + 1:
                dirty, dirty_c = set(), set()
            snaps.append([k + 1, full_k])
    if seg_first is not None:
        k = len(segs)
        end = buf.base + buf.p
        with open(os.path.join(tmp, f"seg-{k:06d}.zst"), "wb") as out:
            out.write(zc.compress(buf.d[seg_start - buf.base:end - buf.base]))
        segs.append([seg_first, int(STAT.unpack_from(stats, len(stats) - STAT.size)[0]), 0])
    snaps = [sp for sp in snaps if sp[0] < len(segs)]
    with open(os.path.join(tmp, "stats.zst"), "wb") as out:
        out.write(zc.compress(bytes(stats)))
    with open(os.path.join(tmp, "keys.pkl.zst"), "wb") as out:
        out.write(zc.compress(pickle.dumps((counts, cold_counts, tick0_keys), protocol=5)))
    meta = {"version": INDEX_VERSION, "src_size": st.st_size, "src_mtime_ns": st.st_mtime_ns,
            "header": header.hex(), "segments": [sg[:2] for sg in segs], "snapshots": snaps}
    with open(os.path.join(tmp, "meta.json"), "w") as out:
        json.dump(meta, out)
    shutil.rmtree(final, ignore_errors=True)
    os.rename(tmp, final)
    if not quiet:
        print(f"statelog: indexed {len(segs)} segments, {len(snaps)} snapshots in {time.time() - t0:.0f}s",
              file=sys.stderr)
    return meta


# show/diff/summary build a missing index inline only for small logs; a
# big one (a week run's index takes minutes) must be indexed on its own:
# `statelog.py index LOG` (oracle.sh does it after recording long runs).
INLINE_INDEX_MB = int(os.environ.get("STATELOG_INLINE_INDEX_MB", "64"))


def ensure_index(path):
    meta = load_index(path)
    if meta is not None:
        return meta
    size_mb = os.stat(_state_path(path)).st_size / 1048576
    if size_mb > INLINE_INDEX_MB:
        raise SystemExit(
            f"statelog: {path} has no seek index and its state.zst is {size_mb:.0f} MB "
            f"(> {INLINE_INDEX_MB} MB): run `statelog.py index {path}` first "
            f"(detached; minutes on a week-long log), or set STATELOG_INLINE_INDEX_MB")
    return build_index(path)


def _unz(path):
    with open(path, "rb") as fh:
        return zstandard.ZstdDecompressor().stream_reader(fh).read()


class Reader:
    """Yields one dict per tick: entries, chunks, texts, end record.
    ticks(start) with start > 0 seeks through the index; base_state and
    base_chunks are then the state before the first yielded tick."""

    def __init__(self, path: str, follow: str | None = None):
        self.path = path
        self.follow = follow
        self.f = open_stream(path, follow)
        magic, ver, self.width, self.height, self.chunk, self.tile_bytes, self.cold_period, self.hot_limit = struct.unpack(
            "<IIiiiiii", self.f.read(32))
        if magic != MAGIC or ver != 1:
            raise SystemExit(f"{path}: not an LSL1 v1 stream")
        self.base_state, self.base_chunks = {}, {}

    def ticks(self, start: int = 0):
        if start > 0 and not self.follow:
            return self._seek(start)
        return _ticks(_Buf(self.f))

    def tick0_entries(self):
        """Tick 0's (key, n) pairs (for Observed.first_tick)."""
        meta = ensure_index(self.path)
        idx = _index_dir(self.path)
        return pickle.loads(_unz(os.path.join(idx, "keys.pkl.zst")))[2], meta

    def _seek(self, start):
        """Loads the snapshot now (base_state is the caller's state from
        here on), then returns the tick generator."""
        meta = ensure_index(self.path)
        idx = _index_dir(self.path)
        segs = meta["segments"]
        k = 0
        while k + 1 < len(segs) and segs[k + 1][0] <= start:
            k += 1
        k0, full = max(sp for sp in meta["snapshots"] if sp[0] <= k)
        if k0 > 0:
            self.base_state, self.base_chunks = pickle.loads(_unz(os.path.join(idx, f"snap-{full:06d}.pkl.zst")))
            if full != k0:
                ds, dc = pickle.loads(_unz(os.path.join(idx, f"snap-{k0:06d}.pkl.zst")))
                self.base_state.update(ds)
                self.base_chunks.update(dc)
        return self._from(idx, segs, k0, start)

    def _from(self, idx, segs, k0, start):
        state, chunks = self.base_state, self.base_chunks
        touched = set()
        for j in range(k0, len(segs)):
            for t in _ticks(_Buf(None, _unz(os.path.join(idx, f"seg-{j:06d}.zst")))):
                if t["tick"] < start:
                    # In place (bytearray) while skipping; bytes again below.
                    for key, flags, n, body in t["entries"]:
                        if flags & FLAG_FULL:
                            state[key] = body
                            touched.discard(key)
                            continue
                        v = state[key]
                        if key not in touched:
                            v = state[key] = bytearray(v)
                            touched.add(key)
                        for off, data in body:
                            v[off:off + len(data)] = data
                    for c, flags, n, body in t["chunks"]:
                        chunks[c] = apply(chunks.get(c), flags, n, body)
                    continue
                for key in touched:
                    if isinstance(state[key], bytearray):
                        state[key] = bytes(state[key])
                touched = set()
                yield t


I32 = struct.Struct("<i")
U32 = struct.Struct("<I")
U32X2 = struct.Struct("<II")
END = struct.Struct("<qQiii")
STAT = struct.Struct("<iiiiiqq")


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


# --- fused decode + flatten (same output as flatten(decode(x))) -------------

_SCU = {k: (s.unpack_from, s.size) for k, s in (
    (2, struct.Struct("<b")), (4, struct.Struct("<h")), (5, struct.Struct("<H")), (6, struct.Struct("<i")),
    (7, struct.Struct("<I")), (8, struct.Struct("<q")), (9, struct.Struct("<Q")), (10, struct.Struct("<f")),
    (11, struct.Struct("<d")))}
_TUP = {k: (name, s.unpack_from, s.size) for k, (name, s) in (
    (20, ("point", struct.Struct("<ii"))), (21, ("point16", struct.Struct("<hh"))),
    (22, ("rect", struct.Struct("<iiii"))), (23, ("vec2", struct.Struct("<ff"))),
    (24, ("vec2d", struct.Struct("<dd"))), (25, ("color", struct.Struct("<BBBB"))),
    (29, ("datetime", struct.Struct("<qi"))))}
_I32U = I32.unpack_from


def _leaf(k, d, o):
    """A fixed-size scalar's value from its payload at o."""
    sc = _SCU.get(k)
    if sc is not None:
        return sc[0](d, o)[0]
    if k == 1:
        return bool(d[o])
    if k == 3:
        return d[o]
    t = _TUP[k]
    return (t[0], *t[1](d, o))


def _ff(d, o, path, out, sp):
    """Decode one value at o straight into out (flatten's paths); returns
    the offset after it. sp gets (start, end, path, kind) for every
    fixed-size scalar payload, in byte order."""
    k = d[o]
    o += 1
    sc = _SCU.get(k)
    if sc is not None:
        e = o + sc[1]
        out[path] = sc[0](d, o)[0]
        sp.append((o, e, path, k))
        return e
    if k == 1 or k == 3:
        out[path] = bool(d[o]) if k == 1 else d[o]
        sp.append((o, o + 1, path, k))
        return o + 1
    if k == 14 or k == 15 or k == 16 or k == 17 or k == 19:
        n = _I32U(d, o)[0]
        o += 4 + (n if n > 0 else 0)
        if k == 19:
            n = _I32U(d, o)[0]
            o += 4
            for _ in range(n):
                ln = _I32U(d, o)[0]
                o += 4
                if ln < 0:
                    name = None
                else:
                    name = d[o:o + ln].decode("utf-8")
                    o += ln
                o = _ff(d, o, f"{path}.{name}", out, sp)
            return o
        if k == 14:
            rank = _I32U(d, o)[0]
            o += 4
            total = 1
            for _ in range(rank):
                total *= _I32U(d, o)[0]
                o += 4
        else:
            total = _I32U(d, o)[0]
            o += 4
        out[path + ".count"] = total
        for i in range(total):
            o = _ff(d, o, f"{path}[{i}]", out, sp)
        return o
    if k == 26:
        return _ff(d, o, path, out, sp)
    t = _TUP.get(k)
    if t is not None:
        e = o + t[2]
        out[path] = (t[0], *t[1](d, o))
        sp.append((o, e, path, k))
        return e
    if k == 0:
        out[path] = None
        return o
    if k == 12:
        n = _I32U(d, o)[0]
        o += 4
        if n < 0:
            out[path] = None
            return o
        out[path] = d[o:o + n].decode("utf-8")
        return o + n
    # Rare kinds (enum, dict, pair, guid, slot): the reference decoder.
    dec = Dec(d)
    dec.o = o - 1
    flatten(dec.value(), path, out)
    return dec.o


class Flat:
    """One entry's flattened value plus where each fixed-size scalar lives
    in its bytes, so an in-place patch re-reads only the scalars it hits."""

    __slots__ = ("vals", "sp", "starts")

    def __init__(self, key, data):
        self.vals = {}
        self.sp = []
        _ff(data, 0, key, self.vals, self.sp)
        self.starts = [s[0] for s in self.sp]

    def patch(self, old, new, body):
        """The changed (path, old value, new value) in byte order, or None
        when a patch touches anything but scalar payloads (then decode
        all of new)."""
        if len(old) != len(new):
            return None
        sp, starts, vals = self.sp, self.starts, self.vals
        hit = {}
        for off, data in body:
            end = off + len(data)
            pos = off
            i = max(bisect.bisect_right(starts, off) - 1, 0)
            while pos < end:
                while i < len(sp) and sp[i][1] <= pos:
                    i += 1
                if i < len(sp) and sp[i][0] <= pos:
                    hit[i] = None
                    pos = sp[i][1]
                    i += 1
                    continue
                # Bytes outside every scalar payload (kinds, counts,
                # strings): fine only when unchanged (patches span gaps).
                stop = min(sp[i][0], end) if i < len(sp) else end
                if old[pos:stop] != new[pos:stop]:
                    return None
                pos = stop
        out = []
        for i in sorted(hit):
            s, _, path, k = sp[i]
            nv = _leaf(k, new, s)
            ov = vals[path]
            if ov != nv and not (ov != ov and nv != nv):
                out.append((path, ov, nv))
            vals[path] = nv
        return out


def field_diff_flat(a, b, limit=40):
    """field_diff on already flattened values."""
    lines = []
    for p, bv in b.items():
        if p not in a:
            lines.append(f"{p}: (absent) -> {fmt(bv)}")
            continue
        av = a[p]
        if av != bv and not (av != av and bv != bv):
            lines.append(f"{p}: {fmt(av)} -> {fmt(bv)}")
    for p in a:
        if p not in b:
            lines.append(f"{p}: {fmt(a[p])} -> (absent)")
    if len(lines) > limit:
        lines = lines[:limit] + [f"... {len(lines) - limit} more"]
    return lines


def show_lines(flats, key, old, new, flags, body, limit):
    """field_diff(key, old, new, limit) for show, decoding as little as
    possible: the flattened value of every shown key is kept; an in-place
    patch re-reads only the scalars it touches, otherwise only new is
    decoded."""
    f = flats.get(key)
    try:
        if f is None:
            f = Flat(key, old)
        if not flags & FLAG_FULL:
            ch = f.patch(old, new, body)
            if ch is not None:
                lines = [f"{p}: {fmt(a)} -> {fmt(b)}" for p, a, b in ch]
                if len(lines) > limit:
                    lines = lines[:limit] + [f"... {len(lines) - limit} more"]
                flats[key] = f
                return lines
        g = Flat(key, new)
    except Exception:  # noqa: BLE001
        flats.pop(key, None)
        return field_diff(key, old, new, limit)
    flats[key] = g
    return field_diff_flat(f.vals, g.vals, limit)


# --- commands ---------------------------------------------------------------

def cmd_summary(args):
    r = Reader(args.log)
    meta = ensure_index(args.log)
    idx = _index_dir(args.log)
    counts, cold_counts, _ = pickle.loads(_unz(os.path.join(idx, "keys.pkl.zst")))
    print(f"world {r.width}x{r.height} chunk {r.chunk} cold_period {r.cold_period} hot_limit {r.hot_limit}")
    print("tick  entries  chunks  hot  cold  bytes  draws")
    for tick, ne, nc, hot, cold, nbytes, draws in STAT.iter_unpack(_unz(os.path.join(idx, "stats.zst"))):
        if tick <= args.rows or tick % args.every == 0:
            print(f"{tick:4d} {ne:8d} {nc:7d} {hot:4d} {cold:5d} {nbytes:7d} {draws:6d}")
    print("\nmost-changed keys after tick 0:")
    for key, c in counts.most_common(args.top):
        print(f"  {c:6d}  {key}" + (f"  (cold refreshes {cold_counts[key]})" if cold_counts[key] else ""))
    _ = meta


def _tick_range(text):
    """'T' or 'T-LAST'."""
    first, _, last = text.partition("-")
    first = int(first)
    return first, int(last) if last else first


def cmd_show(args):
    first, last = _tick_range(args.tick)
    r = Reader(args.log)
    pat = re.compile(args.key) if args.key else None
    it = r.ticks(first)
    state = r.base_state
    flats = {}
    w = sys.stdout.write

    def out(line):
        w(line + "\n")
    for t in it:
        if t["tick"] < first:
            for key, flags, n, body in t["entries"]:
                state[key] = apply(state.get(key), flags, n, body)
            continue
        if t["tick"] > last:
            return
        print(f"tick {t['tick']}: {len(t['entries'])} entries, {len(t['chunks'])} chunks, rand draws {t['rand_draws']} state {t['rand_state']}")
        for ch, txt in t["texts"]:
            print(f"  [{ch}] {txt}")
        for key, flags, n, body in t["entries"]:
            old = state.get(key)
            new = apply(old, flags, n, body)
            # No old value prints nothing (tick 0, new keys); equal bytes
            # (cold refreshes) print nothing either.
            if old is not None and t["tick"] > 0 and new != old and (pat is None or pat.search(key)):
                tag = " (cold refresh)" if flags & FLAG_COLD else ""
                for line in show_lines(flats, key, old, new, flags, body, args.limit):
                    out(f"  {line}{tag}")
            state[key] = new
        for (cx, cy), flags, n, body in t["chunks"]:
            if flags & FLAG_FULL:
                continue
            for off, data in body:
                first_t = off // r.tile_bytes
                last_t = (off + len(data) - 1) // r.tile_bytes
                for ti in range(first_t, last_t + 1):
                    ch = min(r.chunk, r.height - cy * r.chunk)
                    x = cx * r.chunk + ti // ch
                    y = cy * r.chunk + ti % ch
                    print(f"  tile ({x},{y}) changed")
        if t["tick"] >= last:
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


SLDIFF_SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "hellstone", "tools", "sldiff.c")


def sldiff_bin():
    """hellstone/tools/sldiff.c built next to the repo's out/ (rebuilt when
    the source is newer); None when it cannot be built (no cc or zstd.h)."""
    out = os.path.join(os.path.dirname(SLDIFF_SRC), "..", "..", "out", "tools", "sldiff")
    out = os.path.normpath(out)
    try:
        if os.path.exists(out) and os.path.getmtime(out) >= os.path.getmtime(SLDIFF_SRC):
            return out
        os.makedirs(os.path.dirname(out), exist_ok=True)
        tmp = f"{out}.tmp{os.getpid()}"
        r = subprocess.run(["cc", "-std=c11", "-O2", "-o", tmp, SLDIFF_SRC, "-lzstd"],
                           capture_output=True, text=True)
        if r.returncode != 0:
            print(f"statelog: sldiff build failed, using the Python diff: {r.stderr[:200]}", file=sys.stderr)
            return None
        os.rename(tmp, out)
        return out
    except OSError:
        return None


def cmd_diff_c(args, exe):
    """cmd_diff through sldiff (same rules and output, about 10x faster):
    sldiff streams both logs; the differing keys' values come back as files
    and their field-level lines are printed here."""
    import tempfile
    with tempfile.TemporaryDirectory(prefix="sldiff.") as tmp:
        cmd = [exe, args.a, args.b, "--start", str(args.start), "--max", str(args.max),
               "--keys", str(args.keys), "--dump", tmp]
        if args.ignore:
            cmd += ["--ignore", args.ignore]
        if args.follow:
            cmd += ["--follow", args.follow]
        p = subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True)
        for line in p.stdout:
            line = line.rstrip("\n")
            if line.startswith("  @"):
                n, key = line[3:].split(" ", 1)
                with open(os.path.join(tmp, n + ".a"), "rb") as fa, open(os.path.join(tmp, n + ".b"), "rb") as fb:
                    for out in field_diff(key, fa.read(), fb.read(), args.limit):
                        print(f"  {out}")
            else:
                print(line)
            sys.stdout.flush()
        rc = p.wait()
    if rc == 2:
        raise SystemExit(2)
    return rc


def cmd_diff(args):
    """A is the reference (normally the oracle). Keys are compared on ticks
    where A re-encoded them; a difference first seen on a key A had not
    re-encoded waits until A does."""
    exe = None if os.environ.get("STATELOG_PY_DIFF") else sldiff_bin()
    if exe:
        return cmd_diff_c(args, exe)
    ra, rb = Reader(args.a), Reader(args.b, args.follow)
    obs = Observed(ra)
    ta0 = ra.ticks(args.start)
    sa, ca = ra.base_state, ra.base_chunks
    if args.start > 0:
        # The seek skipped tick 0; Observed needs its keys.
        obs.first_tick([(k, 0, n, None) for k, n in ra.tick0_entries()[0]])
    tb0 = rb.ticks(args.start)
    sb, cb = rb.base_state, rb.base_chunks
    pending = set()
    shown = 0
    ign = re.compile(args.ignore) if args.ignore else None
    def aligned():
        """Pairs of A and B ticks. A B log that starts later (a tick_tape
        resume from a snapshot at tick N: its first capture is the whole
        state after tick N) has A's earlier ticks applied first."""
        ia, ib = ta0, tb0
        for tb in ib:
            if tb["tick"] < args.start:
                # B was not seeked (followed): bring its state up to start.
                for key, flags, n, body in tb["entries"]:
                    sb[key] = apply(sb.get(key), flags, n, body)
                for c, flags, n, body in tb["chunks"]:
                    cb[c] = apply(cb.get(c), flags, n, body)
                continue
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


def _index_one(log):
    if load_index(log) is None:
        build_index(log, quiet=True)
        return f"{log}: indexed"
    return f"{log}: current"


def cmd_index(args):
    """Index each LOG whose index is missing or stale, JOBS at a time."""
    if args.jobs <= 1:
        for log in args.logs:
            if load_index(log) is None:
                build_index(log)
            else:
                print(f"statelog: {log}: index is current", file=sys.stderr)
        return 0
    from concurrent.futures import ProcessPoolExecutor
    bad = 0
    with ProcessPoolExecutor(args.jobs) as ex:
        futs = {ex.submit(_index_one, log): log for log in args.logs}
        for fut in futs:
            try:
                print(fut.result(), flush=True)
            except BaseException as e:  # noqa: BLE001
                bad += 1
                print(f"{futs[fut]}: FAILED {e}", flush=True)
    return 1 if bad else 0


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
    p.add_argument("tick", help="TICK or FIRST-LAST")
    p.add_argument("--key")
    p.add_argument("--limit", type=int, default=40)
    p = sub.add_parser("index")
    p.add_argument("logs", nargs="+")
    p.add_argument("--jobs", type=int, default=1)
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
          "rng": cmd_rng, "index": cmd_index}[args.cmd](args)
    sys.exit(rc or 0)


if __name__ == "__main__":
    main()
