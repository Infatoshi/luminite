#!/usr/bin/env python3
"""Compare the projectile defaults dump binary with the oracle jsonl dump."""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import subprocess
import sys
from pathlib import Path
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

DEFAULT_DUMP = Path(
    LUMINITE_ROOT + "/out/cs/tables/dump_entities/projectile_defaults.jsonl"
)
GEN_PATH = Path(__file__).resolve().parent / "gen_projectile_defaults.py"


def fail(msg: str) -> None:
    raise SystemExit("FAIL check_projectile_defaults: " + msg)


def load_gen():
    spec = importlib.util.spec_from_file_location("gen_projectile_defaults", GEN_PATH)
    if spec is None or spec.loader is None:
        fail("cannot import " + str(GEN_PATH))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def load_jsonl(text: str) -> list[dict]:
    rows = []
    for line_no, line in enumerate(text.splitlines(), 1):
        if not line:
            continue
        try:
            row = json.loads(line)
        except json.JSONDecodeError as exc:
            fail("json line " + str(line_no) + ": " + str(exc))
            return []
        if not isinstance(row, dict):
            fail("line " + str(line_no) + " is not an object")
        rows.append(row)
    return rows


def is_f32(v: object) -> bool:
    return (
        isinstance(v, dict)
        and set(v.keys()) == {"bits", "value"}
        and isinstance(v.get("bits"), str)
    )


def mismatch(row_id: object, key: str, expected: object, actual: object) -> None:
    sys.stdout.write(
        "FAIL row_id=%s key=%s expected=%s actual=%s\n"
        % (
            json.dumps(row_id, separators=(",", ":")),
            key,
            json.dumps(expected, separators=(",", ":"), sort_keys=True),
            json.dumps(actual, separators=(",", ":"), sort_keys=True),
        )
    )
    raise SystemExit(1)


def equal(expected: object, actual: object, path: str, row_id: object) -> None:
    if is_f32(expected) or is_f32(actual):
        if not (is_f32(expected) and is_f32(actual)):
            mismatch(row_id, path, expected, actual)
        if str(expected["bits"]).lower() != str(actual["bits"]).lower():
            mismatch(row_id, path, expected, actual)
        return
    if expected is None and actual is None:
        return
    if type(expected) is bool or type(actual) is bool:
        if expected is not actual:
            mismatch(row_id, path, expected, actual)
        return
    if isinstance(expected, int) and isinstance(actual, int) and type(expected) is not bool:
        if expected != actual:
            mismatch(row_id, path, expected, actual)
        return
    if isinstance(expected, str) and isinstance(actual, str):
        if expected != actual:
            mismatch(row_id, path, expected, actual)
        return
    if isinstance(expected, list) and isinstance(actual, list):
        if len(expected) != len(actual):
            mismatch(row_id, path, expected, actual)
        for i, (ev, av) in enumerate(zip(expected, actual)):
            equal(ev, av, "%s[%d]" % (path, i), row_id)
        return
    if isinstance(expected, dict) and isinstance(actual, dict):
        if set(expected.keys()) != set(actual.keys()):
            mismatch(row_id, path, expected, actual)
        for key in expected.keys():
            child = key if path == "" else path + "." + key
            equal(expected[key], actual[key], child, row_id)
        return
    mismatch(row_id, path, expected, actual)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dump", default=str(DEFAULT_DUMP))
    parser.add_argument("--bin", required=True)
    args = parser.parse_args()

    gen = load_gen()
    skipped = {name for name, _reason in gen.SKIPPED}

    dump_path = Path(args.dump)
    raw = dump_path.read_bytes()
    sha = hashlib.sha256(raw).hexdigest()
    expected = load_jsonl(raw.decode("utf-8"))
    if len(expected) != gen.EXPECTED_ROWS:
        fail("dump rows %d want %d" % (len(expected), gen.EXPECTED_ROWS))

    proc = subprocess.run(
        [args.bin],
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if proc.returncode != 0:
        err = proc.stderr.decode("utf-8", errors="replace")
        fail("dump binary rc=%d stderr=%s" % (proc.returncode, err[:2000]))
    actual = load_jsonl(proc.stdout.decode("utf-8"))
    if len(actual) != len(expected):
        fail("actual rows %d expected %d" % (len(actual), len(expected)))

    for i, (exp, act) in enumerate(zip(expected, actual)):
        row_id = exp.get("id", i)
        exp_keys = set(exp.keys())
        act_keys = set(act.keys())
        extra = act_keys - exp_keys
        if extra:
            key = sorted(extra)[0]
            mismatch(row_id, key, None, act[key])
        missing = exp_keys - act_keys
        for key in sorted(missing):
            if key not in skipped:
                mismatch(row_id, key, exp[key], None)
        for key in exp.keys():
            if key in skipped:
                continue
            if key not in act:
                mismatch(row_id, key, exp[key], None)
            equal(exp[key], act[key], key, row_id)

    sys.stdout.write(
        "PASS check_projectile_defaults rows=%d sha256=%s skipped=%d\n"
        % (len(expected), sha, len(skipped))
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
