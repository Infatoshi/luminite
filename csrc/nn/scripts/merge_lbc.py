#!/usr/bin/env python3
"""Streaming LBC1 dataset merger (handles multi-GB files with low RAM)."""

import argparse
import os
import struct
import sys

HDR_FMT = "<4s4I8IIQ"
HDR_SZ = struct.calcsize(HDR_FMT)
assert HDR_SZ == 64


def read_header(path):
    with open(path, "rb") as f:
        raw = f.read(HDR_SZ)
        if len(raw) != HDR_SZ:
            raise ValueError(f"{path}: truncated LBC1 header")
        fields = struct.unpack(HDR_FMT, raw)
        magic, version, num_eps, obs_dim, num_atns = fields[:5]
        act_sizes = fields[5:13]
        total_frames = fields[14]
        if magic != b"LBC1" or version != 1:
            raise ValueError(f"{path}: bad magic/version {magic!r}/{version}")
        offs = struct.unpack(f"<{num_eps + 1}q", f.read(8 * (num_eps + 1)))
        if offs[-1] != total_frames:
            raise ValueError(f"{path}: offset end {offs[-1]} != total_frames {total_frames}")
        obs_off = HDR_SZ + 8 * (num_eps + 1)
        obs_bytes = total_frames * obs_dim * 4
        act_off = obs_off + obs_bytes
        act_bytes = total_frames * num_atns
        return {
            "path": path,
            "num_eps": num_eps,
            "obs_dim": obs_dim,
            "num_atns": num_atns,
            "act_sizes": act_sizes,
            "total_frames": total_frames,
            "offs": offs,
            "obs_off": obs_off,
            "obs_bytes": obs_bytes,
            "act_off": act_off,
            "act_bytes": act_bytes,
        }


def copy_range(src_path, offset, nbytes, dst_f, chunk=16 * 1024 * 1024):
    with open(src_path, "rb") as sf:
        sf.seek(offset)
        rem = nbytes
        while rem > 0:
            buf = sf.read(min(chunk, rem))
            if not buf:
                raise IOError(f"{src_path}: unexpected EOF ({rem} bytes remaining)")
            dst_f.write(buf)
            rem -= len(buf)


def main():
    ap = argparse.ArgumentParser(description="Merge multiple LBC1 trajectory files")
    ap.add_argument("--out", required=True, help="Output merged LBC1 path")
    ap.add_argument("inputs", nargs="+", help="Input LBC1 paths")
    args = ap.parse_args()

    metas = [read_header(p) for p in args.inputs]
    ref = metas[0]
    for m in metas[1:]:
        if (m["obs_dim"], m["num_atns"], m["act_sizes"]) != (
            ref["obs_dim"], ref["num_atns"], ref["act_sizes"]
        ):
            raise ValueError(f"Header mismatch between {ref['path']} and {m['path']}")

    total_eps = sum(m["num_eps"] for m in metas)
    total_frames = sum(m["total_frames"] for m in metas)
    merged_offs = [0]
    base = 0
    for m in metas:
        for o in m["offs"][1:]:
            merged_offs.append(base + o)
        base += m["total_frames"]

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    tmp = args.out + f".tmp.{os.getpid()}"
    with open(tmp, "wb") as out_f:
        hdr = struct.pack(
            HDR_FMT,
            b"LBC1",
            1,
            total_eps,
            ref["obs_dim"],
            ref["num_atns"],
            *ref["act_sizes"],
            0,
            total_frames,
        )
        out_f.write(hdr)
        out_f.write(struct.pack(f"<{len(merged_offs)}q", *merged_offs))
        for m in metas:
            copy_range(m["path"], m["obs_off"], m["obs_bytes"], out_f)
        for m in metas:
            copy_range(m["path"], m["act_off"], m["act_bytes"], out_f)
    os.replace(tmp, args.out)
    mb = os.path.getsize(args.out) / (1024 * 1024)
    print(f"[merge_lbc] wrote {args.out}: inputs={len(metas)} eps={total_eps} frames={total_frames} size_mb={mb:.1f}", flush=True)


if __name__ == "__main__":
    main()
