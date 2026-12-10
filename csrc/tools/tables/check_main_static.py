#!/usr/bin/env python3
"""Compare oracle main_static dump JSONL with the native dump binary."""

from __future__ import annotations

import argparse
import ast
import hashlib
import json
import subprocess
import sys
from pathlib import Path


def fail(msg: str) -> None:
    raise SystemExit("FAIL check_main_static: " + msg)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def load_jsonl(text: str, label: str) -> list[dict]:
    rows: list[dict] = []
    for line_no, line in enumerate(text.splitlines(), 1):
        if line == "":
            continue
        try:
            row = json.loads(line)
        except json.JSONDecodeError as e:
            fail("%s line %d: %s" % (label, line_no, e))
        if not isinstance(row, dict):
            fail("%s line %d is not an object" % (label, line_no))
        rows.append(row)
    return rows


def load_skipped(gen_path: Path) -> dict[str, str]:
    tree = ast.parse(gen_path.read_text(encoding="utf-8"), filename=str(gen_path))
    skipped = None
    for node in tree.body:
        if isinstance(node, ast.AnnAssign) and isinstance(node.target, ast.Name):
            if node.target.id == "SKIPPED" and node.value is not None:
                skipped = ast.literal_eval(node.value)
        if isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Name) and target.id == "SKIPPED":
                    skipped = ast.literal_eval(node.value)
    if skipped is None:
        fail("generator has no SKIPPED dict")
    if not isinstance(skipped, dict):
        fail("SKIPPED is not a dict")
    out: dict[str, str] = {}
    for k, v in skipped.items():
        if not isinstance(k, str) or not isinstance(v, str):
            fail("SKIPPED entries must be field -> reason strings")
        if v.strip() == "":
            fail("SKIPPED %s has an empty reason" % k)
        out[k] = v
    return out


def is_float_token(value: object) -> bool:
    if not isinstance(value, dict):
        return False
    keys = set(value.keys())
    return "bits" in keys and "value" in keys and keys <= {"bits", "value"}


def json_compact(value: object) -> str:
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"), sort_keys=True)


def mismatch(row_id: object, key: str, expected: object, actual: object) -> None:
    sys.stderr.write(
        "first_mismatch row_id=%s key=%s expected=%s actual=%s\n"
        % (row_id, key, json_compact(expected), json_compact(actual))
    )
    raise SystemExit(1)


def compare_values(row_id: object, key: str, expected: object, actual: object) -> None:
    if is_float_token(expected) or is_float_token(actual):
        if not is_float_token(expected) or not is_float_token(actual):
            mismatch(row_id, key, expected, actual)
        exp_bits = str(expected["bits"]).strip().lower()
        act_bits = str(actual["bits"]).strip().lower()
        if exp_bits.startswith("0x"):
            exp_bits = exp_bits[2:]
        if act_bits.startswith("0x"):
            act_bits = act_bits[2:]
        if exp_bits != act_bits:
            mismatch(row_id, key, expected, actual)
        return
    if type(expected) is not type(actual):
        mismatch(row_id, key, expected, actual)
    if expected is None:
        return
    if isinstance(expected, bool):
        if expected is not actual:
            mismatch(row_id, key, expected, actual)
        return
    if isinstance(expected, int):
        if expected != actual:
            mismatch(row_id, key, expected, actual)
        return
    if isinstance(expected, str):
        if expected != actual:
            mismatch(row_id, key, expected, actual)
        return
    if isinstance(expected, list):
        if len(expected) != len(actual):
            mismatch(row_id, key, expected, actual)
        for i, (e, a) in enumerate(zip(expected, actual)):
            compare_values(row_id, "%s[%d]" % (key, i), e, a)
        return
    if isinstance(expected, dict):
        if sorted(expected.keys()) != sorted(actual.keys()):
            mismatch(row_id, key, expected, actual)
        for k in expected:
            compare_values(row_id, "%s.%s" % (key, k), expected[k], actual[k])
        return
    mismatch(row_id, key, expected, actual)


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(
        description="Check native main_static dump against oracle JSONL"
    )
    p.add_argument("--dump", type=Path, required=True)
    p.add_argument("--manifest", type=Path, required=True)
    p.add_argument("--bin", type=Path, required=True)
    p.add_argument("--gen", type=Path, required=True)
    args = p.parse_args(argv)

    if not args.dump.is_file():
        fail("dump missing: " + str(args.dump))
    if not args.manifest.is_file():
        fail("manifest missing: " + str(args.manifest))
    if not args.bin.is_file():
        fail("dump binary missing: " + str(args.bin))
    if not args.gen.is_file():
        fail("generator missing: " + str(args.gen))

    skipped = load_skipped(args.gen)
    digest = sha256_file(args.dump)
    man = json.loads(args.manifest.read_text(encoding="utf-8"))
    try:
        info = man["tables"]["main_static"]
    except (KeyError, TypeError):
        fail("manifest has no tables.main_static")
    if str(info["sha256"]) != digest:
        fail("dump sha256 %s != manifest %s" % (digest, info["sha256"]))

    expected = load_jsonl(args.dump.read_text(encoding="utf-8"), "dump")
    if int(info["rows"]) != len(expected):
        fail("dump rows %d != manifest %s" % (len(expected), info["rows"]))

    proc = subprocess.run(
        [str(args.bin)],
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    if proc.returncode != 0:
        fail("dump binary rc=%d stderr=%s" % (proc.returncode, proc.stderr.strip()))

    actual = load_jsonl(proc.stdout, "native")
    if len(expected) != len(actual):
        mismatch("count", "rows", len(expected), len(actual))

    dump_keys = set(expected[0].keys()) if expected else set()
    for field, reason in skipped.items():
        if field not in dump_keys:
            fail("SKIPPED field %s is not in the dump (%s)" % (field, reason))

    for i, (exp_row, act_row) in enumerate(zip(expected, actual)):
        row_id = exp_row["name"] if "name" in exp_row else i
        exp_keys = set(exp_row.keys())
        act_keys = set(act_row.keys())
        for k in sorted(exp_keys):
            if k in skipped:
                if k in act_keys:
                    mismatch(row_id, k, "skipped", act_row[k])
                continue
            if k not in act_keys:
                mismatch(row_id, k, exp_row[k], "<missing>")
            compare_values(row_id, k, exp_row[k], act_row[k])
        extra = act_keys - exp_keys
        if extra:
            k = sorted(extra)[0]
            mismatch(row_id, k, "<missing>", act_row[k])

    print("PASS tables-main_static-check rows=%d sha256=%s" % (len(expected), digest))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
