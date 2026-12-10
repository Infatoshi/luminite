#!/usr/bin/env python3
"""Compare oracle item_defaults.jsonl to the native dump binary."""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import subprocess
import sys
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

sys.dont_write_bytecode = True

DUMP_DEFAULT = (
    LUMINITE_ROOT + "/out/cs/tables/dump_entities/item_defaults.jsonl"
)


def load_skipped(gen_path: str) -> dict:
    spec = importlib.util.spec_from_file_location("gen_item_defaults", gen_path)
    if spec is None or spec.loader is None:
        raise SystemExit(f"cannot load generator {gen_path}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    skipped = getattr(mod, "SKIPPED", None)
    if not isinstance(skipped, dict):
        raise SystemExit("generator SKIPPED must be a dict")
    return skipped


def is_f32(v) -> bool:
    return isinstance(v, dict) and "bits" in v and "value" in v


def fail(row_id, key, expected, actual) -> None:
    print(
        f"mismatch row_id={row_id} key={key} expected={expected!r} actual={actual!r}",
        file=sys.stderr,
    )
    sys.exit(1)


def cmp_val(row_id, key, exp, act) -> None:
    if is_f32(exp) or is_f32(act):
        if not (is_f32(exp) and is_f32(act)):
            fail(row_id, key, exp, act)
        eb = str(exp["bits"]).lower()
        ab = str(act["bits"]).lower()
        if eb != ab:
            fail(row_id, key, exp, act)
        return
    if exp is None or act is None:
        if exp is not None or act is not None:
            fail(row_id, key, exp, act)
        return
    if isinstance(exp, bool) or isinstance(act, bool):
        if not (isinstance(exp, bool) and isinstance(act, bool) and exp is act):
            fail(row_id, key, exp, act)
        return
    if isinstance(exp, int) and not isinstance(exp, bool):
        if isinstance(act, bool) or not isinstance(act, int) or exp != act:
            fail(row_id, key, exp, act)
        return
    if isinstance(exp, str):
        if not isinstance(act, str) or exp != act:
            fail(row_id, key, exp, act)
        return
    if isinstance(exp, list):
        if not isinstance(act, list) or len(exp) != len(act):
            fail(row_id, key, exp, act)
        for i, (e, a) in enumerate(zip(exp, act)):
            cmp_val(row_id, f"{key}[{i}]", e, a)
        return
    if isinstance(exp, dict):
        if not isinstance(act, dict):
            fail(row_id, key, exp, act)
        ek = list(exp.keys())
        ak = list(act.keys())
        if ek != ak:
            fail(row_id, key, ek, ak)
        for k in ek:
            path = f"{key}.{k}" if key else k
            cmp_val(row_id, path, exp[k], act[k])
        return
    fail(row_id, key, exp, act)


def cmp_row(exp: dict, act: dict, skipped: dict) -> None:
    row_id = exp.get("id", None)
    exp_keys = [k for k in exp.keys() if k not in skipped]
    act_keys = list(act.keys())
    if act_keys != exp_keys:
        # actual must include every non-skipped dump key, in dump order,
        # and must not include unknown keys.
        missing = [k for k in exp_keys if k not in act]
        extra = [k for k in act_keys if k not in exp]
        skipped_missing = [k for k in missing if k in skipped]
        real_missing = [k for k in missing if k not in skipped]
        if real_missing:
            fail(row_id, real_missing[0], exp.get(real_missing[0]), "<missing>")
        if extra:
            fail(row_id, extra[0], "<absent>", act.get(extra[0]))
        if skipped_missing:
            # allowed: skipped fields omitted from C output
            pass
        # key order of remaining keys must match dump order
        act_filtered = [k for k in act_keys if k in exp and k not in skipped]
        if act_filtered != exp_keys:
            fail(row_id, "<key_order>", exp_keys, act_filtered)
    for k in exp_keys:
        if k not in act:
            fail(row_id, k, exp[k], "<missing>")
        cmp_val(row_id, k, exp[k], act[k])


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dump", default=DUMP_DEFAULT)
    ap.add_argument("--bin", required=True)
    ap.add_argument(
        "--gen",
        default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "gen_item_defaults.py"),
    )
    ap.add_argument("--hdr", default="")
    args = ap.parse_args()

    skipped = load_skipped(args.gen)
    dump_sha = sha256_file(args.dump)
    if args.hdr:
        text = open(args.hdr, encoding="utf-8").read()
        if dump_sha not in text:
            print(
                f"mismatch row_id=<header> key=dump_sha256 expected={dump_sha!r} actual=<hdr>",
                file=sys.stderr,
            )
            return 1

    proc = subprocess.Popen(
        [args.bin],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        bufsize=1 << 20,
    )
    assert proc.stdout is not None
    n = 0
    with open(args.dump, encoding="utf-8") as dump_f:
        for exp_line, act_line in zip(dump_f, proc.stdout):
            exp = json.loads(exp_line)
            act = json.loads(act_line)
            cmp_row(exp, act, skipped)
            n += 1
        extra_dump = dump_f.readline()
        extra_act = proc.stdout.readline()
    stderr = proc.stderr.read() if proc.stderr is not None else ""
    rc = proc.wait()
    if rc != 0:
        sys.stderr.write(stderr)
        print(f"dump binary exited {rc}", file=sys.stderr)
        return 1
    if extra_dump.strip():
        print(
            f"mismatch row_id={n} key=<row> expected=<dump-row> actual=<missing>",
            file=sys.stderr,
        )
        return 1
    if extra_act.strip():
        print(
            f"mismatch row_id={n} key=<row> expected=<end> actual=<extra-row>",
            file=sys.stderr,
        )
        return 1
    print(f"ok rows={n} sha256={dump_sha}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
