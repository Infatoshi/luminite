#!/usr/bin/env python3
"""Compare NPC defaults dump JSONL with the native dump binary.

Floats compare by bits. The first mismatch prints row id, key, expected,
actual and exits 1. A dump field that the generator skipped must be listed
in SKIPPED inside gen_npc_defaults.py.
"""

from __future__ import annotations

import argparse
import ast
import json
import subprocess
import sys
from pathlib import Path


def fail(msg: str) -> None:
    raise SystemExit("FAIL check_npc_defaults: " + msg)


def load_skipped(gen_path: Path) -> list:
    tree = ast.parse(gen_path.read_text(encoding="utf-8"))
    for node in tree.body:
        if isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Name) and target.id == "SKIPPED":
                    return ast.literal_eval(node.value)
    fail("SKIPPED not found in %s" % gen_path)
    return []


def skipped_paths(skipped: list) -> set[str]:
    out = set()
    for item in skipped:
        if isinstance(item, dict):
            out.add(str(item["path"]))
        else:
            out.add(str(item))
    return out


def is_float_node(v: object) -> bool:
    return isinstance(v, dict) and set(v.keys()) == {"bits", "value"}


def mismatch(row_id: object, key: str, expected: object, actual: object) -> None:
    print(
        "mismatch row_id=%s key=%s expected=%s actual=%s"
        % (row_id, key, json.dumps(expected, sort_keys=True), json.dumps(actual, sort_keys=True))
    )
    sys.exit(1)


def compare(expected: object, actual: object, row_id: object, key: str) -> None:
    if is_float_node(expected) or is_float_node(actual):
        if not is_float_node(expected) or not is_float_node(actual):
            mismatch(row_id, key, expected, actual)
        if expected["bits"] != actual["bits"]:
            mismatch(row_id, key, expected, actual)
        return
    if type(expected) is not type(actual):
        # json true/false vs 0/1 should not coerce
        mismatch(row_id, key, expected, actual)
    if expected is None:
        return
    if isinstance(expected, dict):
        ek = set(expected.keys())
        ak = set(actual.keys())
        if ek != ak:
            mismatch(row_id, key, expected, actual)
        for k in sorted(ek):
            child = k if key == "" else key + "." + k
            compare(expected[k], actual[k], row_id, child)
        return
    if isinstance(expected, list):
        if len(expected) != len(actual):
            mismatch(row_id, key, expected, actual)
        for i, ev in enumerate(expected):
            compare(ev, actual[i], row_id, "%s[%d]" % (key, i))
        return
    if expected != actual:
        mismatch(row_id, key, expected, actual)


def load_jsonl(text: str, label: str) -> list[dict]:
    rows = []
    for i, line in enumerate(text.splitlines(), 1):
        if not line:
            fail("%s empty line %d" % (label, i))
        try:
            obj = json.loads(line)
        except json.JSONDecodeError as e:
            fail("%s line %d: %s" % (label, i, e))
        if not isinstance(obj, dict):
            fail("%s line %d is not an object" % (label, i))
        rows.append(obj)
    return rows


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dump", required=True)
    ap.add_argument("--bin", required=True)
    ap.add_argument("--gen", required=True)
    args = ap.parse_args()
    dump_path = Path(args.dump)
    gen_path = Path(args.gen)
    bin_path = Path(args.bin)
    if not dump_path.is_file():
        fail("dump not found: %s" % dump_path)
    if not gen_path.is_file():
        fail("generator not found: %s" % gen_path)
    if not bin_path.is_file():
        fail("dump binary not found: %s" % bin_path)

    skipped = skipped_paths(load_skipped(gen_path))
    expected_rows = load_jsonl(dump_path.read_text(encoding="utf-8"), "dump")
    proc = subprocess.run(
        [str(bin_path)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        fail("dump binary rc=%d stderr=%s" % (proc.returncode, proc.stderr[:2000]))
    actual_rows = load_jsonl(proc.stdout, "native")
    if len(expected_rows) != len(actual_rows):
        fail("row count expected=%d actual=%d" % (len(expected_rows), len(actual_rows)))

    for i, exp in enumerate(expected_rows):
        act = actual_rows[i]
        row_id = exp.get("id", i)
        exp_keys = set(exp.keys())
        act_keys = set(act.keys())
        missing = exp_keys - act_keys
        extra = act_keys - exp_keys
        unlisted = missing - skipped
        if unlisted:
            key = sorted(unlisted)[0]
            print(
                "mismatch row_id=%s key=%s expected=%s actual=<missing, not in SKIPPED>"
                % (row_id, key, json.dumps(exp[key], sort_keys=True))
            )
            sys.exit(1)
        if extra:
            key = sorted(extra)[0]
            print(
                "mismatch row_id=%s key=%s expected=<absent> actual=%s"
                % (row_id, key, json.dumps(act[key], sort_keys=True))
            )
            sys.exit(1)
        for key in sorted(exp_keys):
            if key in skipped and key not in act:
                continue
            compare(exp[key], act[key], row_id, key)

    print("PASS npc_defaults rows=%d" % len(expected_rows))
    return 0


if __name__ == "__main__":
    sys.exit(main())
