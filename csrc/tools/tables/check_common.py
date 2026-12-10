"""Compare oracle dump JSONL to a native dump binary stream."""

from __future__ import annotations

import importlib.util
import json
import subprocess
import sys
from pathlib import Path
from typing import Any


def fail(msg: str) -> None:
    raise SystemExit("FAIL tables-check: " + msg)


def load_skipped(gen_path: Path) -> dict[str, str]:
    spec = importlib.util.spec_from_file_location("table_gen_mod", gen_path)
    if spec is None or spec.loader is None:
        fail(f"cannot load generator {gen_path}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    skipped = getattr(mod, "SKIPPED", None)
    if skipped is None:
        fail(f"{gen_path} has no SKIPPED")
    if not isinstance(skipped, dict):
        fail(f"{gen_path} SKIPPED is not a dict")
    return skipped


def load_jsonl_path(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as f:
        for line_no, line in enumerate(f, 1):
            if line.strip() == "":
                continue
            try:
                obj = json.loads(line)
            except json.JSONDecodeError as exc:
                fail(f"{path} line {line_no}: {exc}")
            if not isinstance(obj, dict):
                fail(f"{path} line {line_no}: expected object")
            rows.append(obj)
    return rows


def load_jsonl_text(text: str, where: str) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    for line_no, line in enumerate(text.splitlines(), 1):
        if line.strip() == "":
            continue
        try:
            obj = json.loads(line)
        except json.JSONDecodeError as exc:
            fail(f"{where} line {line_no}: {exc}")
        if not isinstance(obj, dict):
            fail(f"{where} line {line_no}: expected object")
        rows.append(obj)
    return rows


def is_float_obj(value: Any) -> bool:
    if not isinstance(value, dict):
        return False
    if "bits" not in value:
        return False
    bits = value["bits"]
    if not isinstance(bits, str):
        return False
    if len(bits) not in (8, 16):
        return False
    keys = set(value.keys())
    return keys <= {"bits", "value"} and "bits" in keys


def row_id_of(row: dict[str, Any]) -> Any:
    if "id" in row:
        return row["id"]
    if "item_id" in row and "prefix_id" in row:
        return f"{row['item_id']}:{row['prefix_id']}"
    return None


def fmt(value: Any) -> str:
    return json.dumps(value, separators=(",", ":"), ensure_ascii=False)


def mismatch(row_id: Any, key: str, expected: Any, actual: Any) -> None:
    print(
        f"mismatch row_id={row_id} key={key} expected={fmt(expected)} actual={fmt(actual)}",
        file=sys.stderr,
    )
    raise SystemExit(1)


def compare_values(expected: Any, actual: Any, row_id: Any, key: str) -> None:
    if is_float_obj(expected) or is_float_obj(actual):
        if not is_float_obj(expected) or not is_float_obj(actual):
            mismatch(row_id, key, expected, actual)
        if str(expected["bits"]).lower() != str(actual["bits"]).lower():
            mismatch(row_id, key, expected, actual)
        return
    if expected is None or actual is None:
        if expected is not actual:
            mismatch(row_id, key, expected, actual)
        return
    if isinstance(expected, bool) or isinstance(actual, bool):
        if type(expected) is not bool or type(actual) is not bool or expected != actual:
            mismatch(row_id, key, expected, actual)
        return
    if isinstance(expected, dict) and isinstance(actual, dict):
        exp_keys = set(expected.keys())
        act_keys = set(actual.keys())
        if exp_keys != act_keys:
            missing = sorted(exp_keys - act_keys)
            extra = sorted(act_keys - exp_keys)
            mismatch(
                row_id,
                key,
                {"missing": missing, "extra": extra},
                {"expected_keys": sorted(exp_keys), "actual_keys": sorted(act_keys)},
            )
        for sub in sorted(exp_keys):
            compare_values(expected[sub], actual[sub], row_id, key + "." + sub)
        return
    if isinstance(expected, list) and isinstance(actual, list):
        if len(expected) != len(actual):
            mismatch(row_id, key, expected, actual)
        for i, (ev, av) in enumerate(zip(expected, actual)):
            compare_values(ev, av, row_id, f"{key}[{i}]")
        return
    if type(expected) is int and type(actual) is int:
        if expected != actual:
            mismatch(row_id, key, expected, actual)
        return
    if isinstance(expected, str) and isinstance(actual, str):
        if expected != actual:
            mismatch(row_id, key, expected, actual)
        return
    mismatch(row_id, key, expected, actual)


def compare_rows(
    expected_rows: list[dict[str, Any]],
    actual_rows: list[dict[str, Any]],
    skipped: dict[str, str],
) -> None:
    if len(expected_rows) != len(actual_rows):
        fail(f"row count expected={len(expected_rows)} actual={len(actual_rows)}")
    skip_top = set(skipped.keys())
    for i, (exp, act) in enumerate(zip(expected_rows, actual_rows)):
        row_id = row_id_of(exp)
        if row_id is None:
            row_id = i
        exp_keys = set(exp.keys()) - skip_top
        act_keys = set(act.keys())
        for key in sorted(exp_keys):
            if key not in act:
                mismatch(row_id, key, exp[key], None)
            compare_values(exp[key], act[key], row_id, key)
        extra = act_keys - exp_keys
        if extra:
            key = sorted(extra)[0]
            mismatch(row_id, key, None, act[key])


def run_dump_bin(bin_path: Path) -> str:
    if not bin_path.is_file():
        fail(f"dump binary not found: {bin_path}")
    proc = subprocess.run(
        [str(bin_path)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )
    if proc.returncode != 0:
        err = proc.stderr.decode("utf-8", errors="replace")
        fail(f"dump binary rc={proc.returncode}: {err}")
    return proc.stdout.decode("utf-8")


def check_table(
    dump_path: Path,
    bin_path: Path,
    gen_path: Path,
    table_name: str,
) -> None:
    skipped = load_skipped(gen_path)
    expected = load_jsonl_path(dump_path)
    actual_text = run_dump_bin(bin_path)
    actual = load_jsonl_text(actual_text, table_name + " dump binary")
    compare_rows(expected, actual, skipped)
    print(f"PASS {table_name} rows={len(expected)}")
