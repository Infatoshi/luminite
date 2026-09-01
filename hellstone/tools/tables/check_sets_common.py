#!/usr/bin/env python3
"""Compare an oracle JSONL dump with a native dump binary stdout."""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path
from typing import Any


def fail(msg: str) -> None:
    raise SystemExit(msg)


def is_float_token(v: Any) -> bool:
    if not isinstance(v, dict):
        return False
    if set(v.keys()) != {"bits", "value"}:
        return False
    bits = v.get("bits")
    return isinstance(bits, str) and len(bits) in (8, 16)


def load_jsonl(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as fh:
        for lineno, line in enumerate(fh, 1):
            if line.strip() == "":
                continue
            try:
                row = json.loads(line)
            except json.JSONDecodeError as exc:
                fail("FAIL dump json %s:%d: %s" % (path, lineno, exc))
            if not isinstance(row, dict):
                fail("FAIL dump json %s:%d: not an object" % (path, lineno))
            rows.append(row)
    return rows


def parse_stdout(text: str, src: str) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    for lineno, line in enumerate(text.splitlines(), 1):
        if line.strip() == "":
            continue
        try:
            row = json.loads(line)
        except json.JSONDecodeError as exc:
            fail("FAIL %s:%d: %s" % (src, lineno, exc))
        if not isinstance(row, dict):
            fail("FAIL %s:%d: not an object" % (src, lineno))
        rows.append(row)
    return rows


def fmt(v: Any) -> str:
    s = json.dumps(v, sort_keys=True, separators=(",", ":"))
    if len(s) > 240:
        return s[:240] + "..."
    return s


def mismatch(row_id: Any, key: str, expected: Any, actual: Any) -> None:
    fail(
        "mismatch row_id=%s key=%s expected=%s actual=%s"
        % (row_id, key, fmt(expected), fmt(actual))
    )


def compare_value(row_id: Any, key: str, expected: Any, actual: Any) -> None:
    if expected is None or actual is None:
        if expected is not actual:
            mismatch(row_id, key, expected, actual)
        return
    if is_float_token(expected) or is_float_token(actual):
        if not is_float_token(expected) or not is_float_token(actual):
            mismatch(row_id, key, expected, actual)
        if str(expected["bits"]).lower() != str(actual["bits"]).lower():
            mismatch(row_id, key, expected, actual)
        return
    if isinstance(expected, bool) or isinstance(actual, bool):
        if not (isinstance(expected, bool) and isinstance(actual, bool) and expected is actual):
            mismatch(row_id, key, expected, actual)
        return
    if isinstance(expected, dict) and isinstance(actual, dict):
        keys = sorted(set(expected.keys()) | set(actual.keys()))
        for sub in keys:
            if sub not in expected:
                mismatch(row_id, key + "." + sub, "<missing>", actual[sub])
            if sub not in actual:
                mismatch(row_id, key + "." + sub, expected[sub], "<missing>")
            compare_value(row_id, key + "." + sub, expected[sub], actual[sub])
        return
    if isinstance(expected, list) and isinstance(actual, list):
        if len(expected) != len(actual):
            mismatch(row_id, key, expected, actual)
        for i, (e, a) in enumerate(zip(expected, actual)):
            compare_value(row_id, "%s[%d]" % (key, i), e, a)
        return
    if expected != actual:
        mismatch(row_id, key, expected, actual)


def compare_rows(
    expected: list[dict[str, Any]],
    actual: list[dict[str, Any]],
    skipped: dict[str, str],
) -> None:
    if len(expected) != len(actual):
        fail("mismatch row count expected=%d actual=%d" % (len(expected), len(actual)))
    skip_keys = set(skipped)
    for i, (erow, arow) in enumerate(zip(expected, actual)):
        row_id = erow.get("id", i)
        ekeys = set(erow.keys())
        akeys = set(arow.keys())
        missing = (ekeys - akeys) - skip_keys
        if missing:
            key = sorted(missing)[0]
            fail(
                "mismatch row_id=%s key=%s expected=%s actual=<missing> "
                "(add to SKIPPED to omit a field)"
                % (row_id, key, fmt(erow[key]))
            )
        extra = akeys - ekeys
        if extra:
            key = sorted(extra)[0]
            mismatch(row_id, key, "<missing>", arow[key])
        for key in sorted(ekeys & akeys):
            compare_value(row_id, key, erow[key], arow[key])


def run_check(dump: Path, binary: Path, skipped: dict[str, str], table: str) -> None:
    if not dump.is_file():
        fail("FAIL dump not found: %s" % dump)
    if not binary.is_file():
        fail("FAIL dump binary not found: %s" % binary)
    expected = load_jsonl(dump)
    proc = subprocess.run(
        [str(binary)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        err = proc.stderr.strip() or proc.stdout.strip()
        fail("FAIL %s dump binary rc=%d %s" % (table, proc.returncode, err))
    actual = parse_stdout(proc.stdout, str(binary))
    compare_rows(expected, actual, skipped)
    print("PASS tables-%s-check rows=%d" % (table, len(expected)))
