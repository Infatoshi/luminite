#!/usr/bin/env python3
"""Generate hellstone npc_drops C table from the oracle dump.

Source of truth: out/cs/tables/dump_world/npc_drops.jsonl
Producer: LuminiteDumpWorld.DumpNpcDrops. Do not hand-edit the emitted C.

Rows are {id, rules} from ItemDropDatabase.GetRulesForNPCID. Nested rule
trees are flattened into a rule pool with parent and child offsets.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path
from typing import Any
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

# Fields present in the dump that this generator cannot store. The check
# fails if a dump field is omitted without an entry here.
SKIPPED = {
}

DEFAULT_DUMP = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world/npc_drops.jsonl")
DEFAULT_MANIFEST = Path(LUMINITE_ROOT + "/out/cs/tables/dump_world/manifest.json")
DEFAULT_HEADER = Path("include/terraria/tables/npc_drops.h")
DEFAULT_SOURCE = Path("src/tables/npc_drops.c")

FIELD_ORIGIN = {
    "id": "loop id in [0, NPCID.Count) from DumpNpcDrops",
    "rules": "ItemDropDatabase.GetRulesForNPCID(id, includeGlobalDrops: true) via TokenDropRule",
}

# Sorted key names that appear on any flattened rule-like object
# (IItemDropRule, DropOneByOne.Parameters, or a cycle stub).
RULE_KEYS = (
    "amount_dropped_maximum",
    "amount_dropped_minimum",
    "bonus_max_drops_per_chunk_per_player",
    "bonus_min_drops_per_chunk_per_player",
    "chained",
    "chance_denominator",
    "chance_numerator",
    "class",
    "condition",
    "cycle",
    "drop_count",
    "drop_ids",
    "dummy_condition",
    "item_id",
    "maximum_item_drops_count",
    "maximum_stack_per_chunk_base",
    "minimum_item_drops_count",
    "minimum_stack_per_chunk_base",
    "options",
    "parameters",
    "rule_for_default",
    "rule_for_expert_mode",
    "rule_for_expertmode",
    "rule_for_master_mode",
    "rule_for_normal_mode",
    "times_to_roll",
)

INT_KEYS = (
    "amount_dropped_maximum",
    "amount_dropped_minimum",
    "bonus_max_drops_per_chunk_per_player",
    "bonus_min_drops_per_chunk_per_player",
    "chance_denominator",
    "chance_numerator",
    "drop_count",
    "item_id",
    "maximum_item_drops_count",
    "maximum_stack_per_chunk_base",
    "minimum_item_drops_count",
    "minimum_stack_per_chunk_base",
    "times_to_roll",
)

NESTED_KEYS = (
    "parameters",
    "rule_for_default",
    "rule_for_expert_mode",
    "rule_for_expertmode",
    "rule_for_master_mode",
    "rule_for_normal_mode",
)

COND_KEYS = ("class", "description", "needed_name", "needed_wave")
CHAIN_KEYS = ("hide_loot_report", "kind", "rule")

KEY_INDEX = {name: i for i, name in enumerate(RULE_KEYS)}
COND_ABSENT = -1
COND_NULL = -2


def fail(msg: str) -> None:
    raise SystemExit("FAIL gen_npc_drops: " + msg)


def require_int(value: object, where: str) -> int:
    if type(value) is not int:
        fail("%s: expected int, got %s" % (where, type(value).__name__))
    return int(value)


def require_bool(value: object, where: str) -> int:
    if type(value) is not bool:
        fail("%s: expected bool, got %s" % (where, type(value).__name__))
    return 1 if value else 0


def require_str(value: object, where: str) -> str:
    if type(value) is not str:
        fail("%s: expected str, got %s" % (where, type(value).__name__))
    return value


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def load_rows(path: Path) -> list[dict]:
    rows: list[dict] = []
    with path.open("r", encoding="utf-8") as f:
        for line_no, line in enumerate(f, 1):
            if line.strip() == "":
                continue
            try:
                row = json.loads(line)
            except json.JSONDecodeError as e:
                fail("dump line %d: %s" % (line_no, e))
            if not isinstance(row, dict):
                fail("dump line %d is not an object" % line_no)
            rows.append(row)
    if not rows:
        fail("dump is empty")
    return rows


def ident(name: str) -> str:
    out = []
    for ch in name:
        if ch.isalnum() or ch == "_":
            out.append(ch)
        else:
            out.append("_")
    s = "".join(out)
    if not s or s[0].isdigit():
        s = "f_" + s
    return s


def key_enum(name: str) -> str:
    return "TR_NPC_DROPS_K_" + ident(name).upper()


def c_escape_bytes(data: bytes) -> list[str]:
    lines: list[str] = []
    i = 0
    n = len(data)
    while i < n:
        chunk = bytearray()
        while i < n:
            b = data[i]
            i += 1
            if b == 0:
                break
            if b in (0x22, 0x5C):
                chunk.extend(b"\\" + bytes([b]))
            elif 32 <= b <= 126 and b != 0x3F:
                chunk.append(b)
            else:
                chunk.extend(("\\x%02x" % b).encode("ascii"))
        lines.append('    "%s\\0"' % chunk.decode("ascii"))
    if not lines:
        lines.append('    "\\0"')
    return lines


def emit_array(ctype: str, name: str, values: list[int], per_line: int) -> str:
    if not values:
        return "static const %s %s[1] = {0};\n" % (ctype, name)
    parts = ["static const %s %s[%d] = {\n" % (ctype, name, len(values))]
    i = 0
    n = len(values)
    while i < n:
        chunk = values[i : i + per_line]
        parts.append("    " + ",".join(str(int(v)) for v in chunk) + ",\n")
        i += per_line
    parts.append("};\n")
    return "".join(parts)


def write_if_changed(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file() and path.read_text(encoding="utf-8") == text:
        return
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    tmp.replace(path)


class StrTab:
    def __init__(self) -> None:
        self.order: list[str] = []
        self.idx: dict[str, int] = {}

    def add(self, s: str) -> int:
        if s not in self.idx:
            self.idx[s] = len(self.order)
            self.order.append(s)
        return self.idx[s]

    def blob(self) -> tuple[bytes, list[int]]:
        buf = bytearray()
        offs: list[int] = []
        if not self.order:
            buf.append(0)
            return bytes(buf), [0]
        for s in self.order:
            offs.append(len(buf))
            encoded = s.encode("utf-8")
            if b"\x00" in encoded:
                fail("string contains NUL")
            buf.extend(encoded)
            buf.append(0)
        return bytes(buf), offs


class CondRec:
    __slots__ = ("class_s", "description", "needed_name", "needed_wave")

    def __init__(self, obj: dict) -> None:
        extra = set(obj.keys()) - set(COND_KEYS)
        if extra:
            fail("condition has unrepresentable keys %s" % sorted(extra))
        if "class" not in obj or "description" not in obj:
            fail("condition missing class or description")
        self.class_s = require_str(obj["class"], "condition.class")
        self.description = require_str(obj["description"], "condition.description")
        if "needed_name" in obj:
            self.needed_name: str | None = require_str(obj["needed_name"], "condition.needed_name")
        else:
            self.needed_name = None
        if "needed_wave" in obj:
            self.needed_wave: int | None = require_int(obj["needed_wave"], "condition.needed_wave")
        else:
            self.needed_wave = None

    def as_dict(self) -> dict:
        out: dict[str, Any] = {"class": self.class_s, "description": self.description}
        if self.needed_name is not None:
            out["needed_name"] = self.needed_name
        if self.needed_wave is not None:
            out["needed_wave"] = self.needed_wave
        return out


class RuleRec:
    __slots__ = (
        "parent",
        "present",
        "class_s",
        "cycle",
        "ints",
        "condition",
        "dummy",
        "nested",
        "chained",
        "drop_ids",
        "options",
        "children",
    )

    def __init__(self, parent: int) -> None:
        self.parent = parent
        self.present = 0
        self.class_s = ""
        self.cycle = 0
        self.ints = {k: 0 for k in INT_KEYS}
        self.condition = COND_ABSENT
        self.dummy = COND_ABSENT
        self.nested = {k: -1 for k in NESTED_KEYS}
        self.chained: list[tuple[int, str, int]] = []
        self.drop_ids: list[int] = []
        self.options: list[int] = []
        self.children: list[int] = []

    def has(self, key: str) -> bool:
        return (self.present & (1 << KEY_INDEX[key])) != 0

    def mark(self, key: str) -> None:
        self.present |= 1 << KEY_INDEX[key]


class Flatten:
    def __init__(self) -> None:
        self.rules: list[RuleRec] = []
        self.conds: list[CondRec] = []
        self.cond_map: dict[str, int] = {}
        self.roots: list[list[int]] = []
        self.ids: list[int] = []

    def intern_cond(self, obj: object, where: str) -> int:
        if not isinstance(obj, dict):
            fail("%s: condition is not an object" % where)
        rec = CondRec(obj)
        key = json.dumps(rec.as_dict(), sort_keys=True, separators=(",", ":"))
        if key not in self.cond_map:
            self.cond_map[key] = len(self.conds)
            self.conds.append(rec)
        return self.cond_map[key]

    def add_rule(self, obj: object, parent: int, where: str) -> int:
        if not isinstance(obj, dict):
            fail("%s: rule is not an object" % where)
        extra = set(obj.keys()) - set(RULE_KEYS)
        if extra:
            fail("%s: unrepresentable keys %s; add representation or SKIPPED" % (where, sorted(extra)))
        if "class" not in obj:
            fail("%s: rule missing class" % where)
        idx = len(self.rules)
        rec = RuleRec(parent)
        self.rules.append(rec)
        rec.class_s = require_str(obj["class"], where + ".class")
        rec.mark("class")

        if "cycle" in obj:
            rec.cycle = require_bool(obj["cycle"], where + ".cycle")
            rec.mark("cycle")
            unexpected = set(obj.keys()) - {"class", "cycle"}
            if unexpected:
                fail("%s: cycle stub has extra keys %s" % (where, sorted(unexpected)))
            return idx

        for key in INT_KEYS:
            if key in obj:
                rec.ints[key] = require_int(obj[key], where + "." + key)
                rec.mark(key)

        if "condition" in obj:
            rec.mark("condition")
            if obj["condition"] is None:
                rec.condition = COND_NULL
            else:
                rec.condition = self.intern_cond(obj["condition"], where + ".condition")

        if "dummy_condition" in obj:
            rec.mark("dummy_condition")
            if obj["dummy_condition"] is None:
                fail("%s.dummy_condition is null" % where)
            rec.dummy = self.intern_cond(obj["dummy_condition"], where + ".dummy_condition")

        if "drop_ids" in obj:
            rec.mark("drop_ids")
            ids = obj["drop_ids"]
            if not isinstance(ids, list):
                fail("%s.drop_ids is not a list" % where)
            rec.drop_ids = [require_int(x, where + ".drop_ids[]") for x in ids]

        if "options" in obj:
            rec.mark("options")
            opts = obj["options"]
            if not isinstance(opts, list):
                fail("%s.options is not a list" % where)
            for i, item in enumerate(opts):
                rec.options.append(self.add_rule(item, idx, "%s.options[%d]" % (where, i)))

        for key in NESTED_KEYS:
            if key in obj:
                rec.mark(key)
                rec.nested[key] = self.add_rule(obj[key], idx, where + "." + key)

        if "chained" in obj:
            rec.mark("chained")
            chains = obj["chained"]
            if not isinstance(chains, list):
                fail("%s.chained is not a list" % where)
            for i, ch in enumerate(chains):
                cwhere = "%s.chained[%d]" % (where, i)
                if not isinstance(ch, dict):
                    fail("%s is not an object" % cwhere)
                extra_ch = set(ch.keys()) - set(CHAIN_KEYS)
                if extra_ch:
                    fail("%s: unrepresentable keys %s" % (cwhere, sorted(extra_ch)))
                for need in CHAIN_KEYS:
                    if need not in ch:
                        fail("%s missing %s" % (cwhere, need))
                hide = require_bool(ch["hide_loot_report"], cwhere + ".hide_loot_report")
                kind = require_str(ch["kind"], cwhere + ".kind")
                child = self.add_rule(ch["rule"], idx, cwhere + ".rule")
                rec.chained.append((hide, kind, child))

        children: list[int] = []
        for key in NESTED_KEYS:
            if rec.has(key):
                children.append(rec.nested[key])
        children.extend(rec.options)
        children.extend(ch[2] for ch in rec.chained)
        rec.children = children
        return idx

    def ingest(self, rows: list[dict]) -> None:
        for i, row in enumerate(rows):
            rid = require_int(row.get("id"), "row %d id" % i)
            if rid != i:
                fail("row %d id is %r, want %d" % (i, row.get("id"), i))
            rules = row.get("rules")
            if not isinstance(rules, list):
                fail("row %d rules is not a list" % i)
            self.ids.append(rid)
            root_ids: list[int] = []
            for j, rule in enumerate(rules):
                root_ids.append(self.add_rule(rule, -1, "row %d rules[%d]" % (i, j)))
            self.roots.append(root_ids)

    def reconstruct_cond(self, idx: int) -> dict:
        return self.conds[idx].as_dict()

    def reconstruct_rule(self, idx: int) -> dict:
        rec = self.rules[idx]
        out: dict[str, Any] = {}
        for key in RULE_KEYS:
            if not rec.has(key):
                continue
            if key == "class":
                out[key] = rec.class_s
            elif key == "cycle":
                out[key] = bool(rec.cycle)
            elif key in INT_KEYS:
                out[key] = rec.ints[key]
            elif key == "condition":
                if rec.condition == COND_NULL:
                    out[key] = None
                else:
                    out[key] = self.reconstruct_cond(rec.condition)
            elif key == "dummy_condition":
                out[key] = self.reconstruct_cond(rec.dummy)
            elif key == "drop_ids":
                out[key] = list(rec.drop_ids)
            elif key == "options":
                out[key] = [self.reconstruct_rule(c) for c in rec.options]
            elif key == "chained":
                chained = []
                for hide, kind, child in rec.chained:
                    chained.append(
                        {
                            "hide_loot_report": bool(hide),
                            "kind": kind,
                            "rule": self.reconstruct_rule(child),
                        }
                    )
                out[key] = chained
            elif key in NESTED_KEYS:
                out[key] = self.reconstruct_rule(rec.nested[key])
            else:
                fail("reconstruct missing handler for " + key)
        return out

    def self_check(self, rows: list[dict]) -> None:
        for i, row in enumerate(rows):
            got_rules = [self.reconstruct_rule(idx) for idx in self.roots[i]]
            got = {"id": self.ids[i], "rules": got_rules}
            if got != row:
                fail("generator reconstruct mismatch row id=%s" % row.get("id"))


def values_equal(expected: object, actual: object) -> bool:
    return expected == actual


def emit_header(n_rows: int, n_rules: int, n_conds: int, digest: str) -> str:
    lines = []
    lines.append("/* Generated by hellstone/tools/tables/gen_npc_drops.py. Do not hand-edit.\n")
    lines.append(" * dump sha256 %s\n" % digest)
    lines.append(" * rows %d\n" % n_rows)
    lines.append(" * rules %d\n" % n_rules)
    lines.append(" * conditions %d\n" % n_conds)
    lines.append(" *\n")
    lines.append(" * Field origins (LuminiteDumpWorld.DumpNpcDrops):\n")
    for k in ("id", "rules"):
        origin = FIELD_ORIGIN.get(k, "dump key")
        if k in SKIPPED:
            lines.append(" *   %s SKIPPED: %s\n" % (k, SKIPPED[k]))
        else:
            lines.append(" *   %s <- %s\n" % (k, origin))
    lines.append(" * Nested rule objects are flattened into a rule pool with parent\n")
    lines.append(" * and child offsets. TokenDropRule writes class, instance members\n")
    lines.append(" * (snake_case), and chained via TokenChain. TokenCondition writes\n")
    lines.append(" * class, description, and remaining instance members.\n")
    lines.append(" */\n")
    lines.append("#ifndef TERRARIA_TABLES_NPC_DROPS_H\n")
    lines.append("#define TERRARIA_TABLES_NPC_DROPS_H\n\n")
    lines.append("#include <stdint.h>\n\n")
    lines.append("enum { TR_NPC_DROPS_COUNT = %d };\n" % n_rows)
    lines.append("enum { TR_NPC_DROPS_RULE_COUNT = %d };\n" % n_rules)
    lines.append("enum { TR_NPC_DROPS_CONDITION_COUNT = %d };\n\n" % n_conds)
    lines.append('#define TR_NPC_DROPS_DUMP_SHA256 "%s"\n\n' % digest)
    lines.append("enum {\n")
    for i, key in enumerate(RULE_KEYS):
        comma = "," if i + 1 < len(RULE_KEYS) else ""
        lines.append("    %s = %d%s\n" % (key_enum(key), i, comma))
    lines.append("};\n")
    lines.append("enum { TR_NPC_DROPS_K_COUNT = %d };\n\n" % len(RULE_KEYS))
    lines.append("int tr_npc_drops_count(void);\n")
    lines.append("int tr_npc_drops_rule_count(void);\n")
    lines.append("const char *tr_npc_drops_dump_sha256(void);\n")
    lines.append("int tr_npc_drops_row_ok(int row);\n")
    lines.append("int tr_npc_drops_rule_ok(int rule);\n")
    lines.append("int32_t tr_npc_drops_id(int row);\n\n")
    lines.append("int tr_npc_drops_rules_count(int row);\n")
    lines.append("int32_t tr_npc_drops_rules_at(int row, int i);\n\n")
    lines.append("int32_t tr_npc_drops_rule_parent(int rule);\n")
    lines.append("int tr_npc_drops_rule_children_count(int rule);\n")
    lines.append("int32_t tr_npc_drops_rule_child_at(int rule, int i);\n\n")
    lines.append("int tr_npc_drops_known_key_count(void);\n")
    lines.append("const char *tr_npc_drops_known_key_at(int k);\n")
    lines.append("int tr_npc_drops_rule_has(int rule, int k);\n\n")
    lines.append("const char *tr_npc_drops_rule_class(int rule);\n")
    lines.append("int tr_npc_drops_rule_cycle(int rule);\n\n")
    for key in INT_KEYS:
        lines.append("int32_t tr_npc_drops_rule_%s(int rule);\n" % ident(key))
    lines.append("\n")
    lines.append("int tr_npc_drops_rule_drop_ids_count(int rule);\n")
    lines.append("int32_t tr_npc_drops_rule_drop_ids_at(int rule, int i);\n\n")
    lines.append("int tr_npc_drops_rule_chained_count(int rule);\n")
    lines.append("int tr_npc_drops_rule_chained_hide_loot_report(int rule, int i);\n")
    lines.append("const char *tr_npc_drops_rule_chained_kind(int rule, int i);\n")
    lines.append("int32_t tr_npc_drops_rule_chained_rule(int rule, int i);\n\n")
    lines.append("int tr_npc_drops_rule_options_count(int rule);\n")
    lines.append("int32_t tr_npc_drops_rule_options_at(int rule, int i);\n\n")
    for key in NESTED_KEYS:
        lines.append("int32_t tr_npc_drops_rule_%s(int rule);\n" % ident(key))
    lines.append("\n")
    lines.append("int tr_npc_drops_rule_condition_is_null(int rule);\n")
    lines.append("const char *tr_npc_drops_rule_condition_class(int rule);\n")
    lines.append("const char *tr_npc_drops_rule_condition_description(int rule);\n")
    lines.append("int tr_npc_drops_rule_condition_has_needed_name(int rule);\n")
    lines.append("const char *tr_npc_drops_rule_condition_needed_name(int rule);\n")
    lines.append("int tr_npc_drops_rule_condition_has_needed_wave(int rule);\n")
    lines.append("int32_t tr_npc_drops_rule_condition_needed_wave(int rule);\n\n")
    lines.append("const char *tr_npc_drops_rule_dummy_condition_class(int rule);\n")
    lines.append("const char *tr_npc_drops_rule_dummy_condition_description(int rule);\n")
    lines.append("int tr_npc_drops_rule_dummy_condition_has_needed_name(int rule);\n")
    lines.append("const char *tr_npc_drops_rule_dummy_condition_needed_name(int rule);\n")
    lines.append("int tr_npc_drops_rule_dummy_condition_has_needed_wave(int rule);\n")
    lines.append("int32_t tr_npc_drops_rule_dummy_condition_needed_wave(int rule);\n\n")
    lines.append("#endif\n")
    return "".join(lines)


def emit_source(flat: Flatten, strtab: StrTab, str_blob: bytes, str_off: list[int]) -> str:
    n_rows = len(flat.ids)
    n_rules = len(flat.rules)
    n_conds = len(flat.conds)
    lines = []
    lines.append("/* Generated by hellstone/tools/tables/gen_npc_drops.py. Do not hand-edit. */\n")
    lines.append('#include "terraria/tables/npc_drops.h"\n\n')
    lines.append("static const char k_str[] =\n")
    lines.append("\n".join(c_escape_bytes(str_blob)))
    lines.append(";\n\n")
    lines.append(emit_array("uint32_t", "k_str_off", str_off, 16))
    lines.append("\n")

    key_sids = [strtab.add(k) for k in RULE_KEYS]
    lines.append(emit_array("uint32_t", "k_key_sid", key_sids, 16))
    lines.append("\n")

    lines.append(emit_array("int32_t", "k_id", flat.ids, 16))

    root_pool: list[int] = []
    root_off: list[int] = []
    root_count: list[int] = []
    for roots in flat.roots:
        root_off.append(len(root_pool))
        root_count.append(len(roots))
        root_pool.extend(roots)
    lines.append(emit_array("int32_t", "k_rules_pool", root_pool, 16))
    lines.append(emit_array("uint32_t", "k_rules_off", root_off, 16))
    lines.append(emit_array("uint32_t", "k_rules_count", root_count, 16))
    lines.append("\n")

    parent = [r.parent for r in flat.rules]
    present = [r.present for r in flat.rules]
    class_sid = [strtab.add(r.class_s) for r in flat.rules]
    cycle = [r.cycle for r in flat.rules]
    lines.append(emit_array("int32_t", "k_parent", parent, 16))
    lines.append(emit_array("uint32_t", "k_present", present, 8))
    lines.append(emit_array("uint32_t", "k_class_sid", class_sid, 16))
    lines.append(emit_array("uint8_t", "k_cycle", cycle, 32))
    lines.append("\n")

    for key in INT_KEYS:
        fn = ident(key)
        vals = [r.ints[key] for r in flat.rules]
        lines.append(emit_array("int32_t", "k_%s" % fn, vals, 16))
    lines.append("\n")

    cond_idx = [r.condition for r in flat.rules]
    dummy_idx = [r.dummy for r in flat.rules]
    lines.append(emit_array("int32_t", "k_condition", cond_idx, 16))
    lines.append(emit_array("int32_t", "k_dummy_condition", dummy_idx, 16))
    lines.append("\n")

    for key in NESTED_KEYS:
        fn = ident(key)
        vals = [r.nested[key] for r in flat.rules]
        lines.append(emit_array("int32_t", "k_%s" % fn, vals, 16))
    lines.append("\n")

    drop_pool: list[int] = []
    drop_off: list[int] = []
    drop_count: list[int] = []
    opt_pool: list[int] = []
    opt_off: list[int] = []
    opt_count: list[int] = []
    child_pool: list[int] = []
    child_off: list[int] = []
    child_count: list[int] = []
    chain_hide: list[int] = []
    chain_kind: list[int] = []
    chain_rule: list[int] = []
    chain_off: list[int] = []
    chain_count: list[int] = []
    for r in flat.rules:
        drop_off.append(len(drop_pool))
        drop_count.append(len(r.drop_ids))
        drop_pool.extend(r.drop_ids)
        opt_off.append(len(opt_pool))
        opt_count.append(len(r.options))
        opt_pool.extend(r.options)
        child_off.append(len(child_pool))
        child_count.append(len(r.children))
        child_pool.extend(r.children)
        chain_off.append(len(chain_hide))
        chain_count.append(len(r.chained))
        for hide, kind, child in r.chained:
            chain_hide.append(hide)
            chain_kind.append(strtab.add(kind))
            chain_rule.append(child)

    lines.append(emit_array("int32_t", "k_drop_ids_pool", drop_pool, 16))
    lines.append(emit_array("uint32_t", "k_drop_ids_off", drop_off, 16))
    lines.append(emit_array("uint32_t", "k_drop_ids_count", drop_count, 16))
    lines.append(emit_array("int32_t", "k_options_pool", opt_pool, 16))
    lines.append(emit_array("uint32_t", "k_options_off", opt_off, 16))
    lines.append(emit_array("uint32_t", "k_options_count", opt_count, 16))
    lines.append(emit_array("int32_t", "k_child_pool", child_pool, 16))
    lines.append(emit_array("uint32_t", "k_child_off", child_off, 16))
    lines.append(emit_array("uint32_t", "k_child_count", child_count, 16))
    lines.append(emit_array("uint8_t", "k_chain_hide", chain_hide, 32))
    lines.append(emit_array("uint32_t", "k_chain_kind_sid", chain_kind, 16))
    lines.append(emit_array("int32_t", "k_chain_rule", chain_rule, 16))
    lines.append(emit_array("uint32_t", "k_chained_off", chain_off, 16))
    lines.append(emit_array("uint32_t", "k_chained_count", chain_count, 16))
    lines.append("\n")

    cond_class = [strtab.add(c.class_s) for c in flat.conds]
    cond_desc = [strtab.add(c.description) for c in flat.conds]
    cond_has_name = [1 if c.needed_name is not None else 0 for c in flat.conds]
    cond_name = [strtab.add(c.needed_name) if c.needed_name is not None else 0 for c in flat.conds]
    cond_has_wave = [1 if c.needed_wave is not None else 0 for c in flat.conds]
    cond_wave = [c.needed_wave if c.needed_wave is not None else 0 for c in flat.conds]
    lines.append(emit_array("uint32_t", "k_cond_class_sid", cond_class, 16))
    lines.append(emit_array("uint32_t", "k_cond_desc_sid", cond_desc, 16))
    lines.append(emit_array("uint8_t", "k_cond_has_needed_name", cond_has_name, 32))
    lines.append(emit_array("uint32_t", "k_cond_needed_name_sid", cond_name, 16))
    lines.append(emit_array("uint8_t", "k_cond_has_needed_wave", cond_has_wave, 32))
    lines.append(emit_array("int32_t", "k_cond_needed_wave", cond_wave, 16))
    lines.append("\n")

    lines.append(
        "int tr_npc_drops_count(void)\n"
        "{\n"
        "    return TR_NPC_DROPS_COUNT;\n"
        "}\n\n"
        "int tr_npc_drops_rule_count(void)\n"
        "{\n"
        "    return TR_NPC_DROPS_RULE_COUNT;\n"
        "}\n\n"
        "const char *tr_npc_drops_dump_sha256(void)\n"
        "{\n"
        "    return TR_NPC_DROPS_DUMP_SHA256;\n"
        "}\n\n"
        "int tr_npc_drops_row_ok(int row)\n"
        "{\n"
        "    return row >= 0 && row < TR_NPC_DROPS_COUNT;\n"
        "}\n\n"
        "int tr_npc_drops_rule_ok(int rule)\n"
        "{\n"
        "    return rule >= 0 && rule < TR_NPC_DROPS_RULE_COUNT;\n"
        "}\n\n"
        "static int npc_drops_row_slot_ok(int row, int i, const uint32_t *counts)\n"
        "{\n"
        "    if (!tr_npc_drops_row_ok(row) || i < 0)\n"
        "        return 0;\n"
        "    return (uint32_t)i < counts[row];\n"
        "}\n\n"
        "static int npc_drops_rule_slot_ok(int rule, int i, const uint32_t *counts)\n"
        "{\n"
        "    if (!tr_npc_drops_rule_ok(rule) || i < 0)\n"
        "        return 0;\n"
        "    return (uint32_t)i < counts[rule];\n"
        "}\n\n"
        "static const char *npc_drops_str(uint32_t sid)\n"
        "{\n"
        "    return k_str + k_str_off[sid];\n"
        "}\n\n"
        "static int npc_drops_cond_ok(int32_t cond)\n"
        "{\n"
        "    return cond >= 0 && cond < TR_NPC_DROPS_CONDITION_COUNT;\n"
        "}\n\n"
    )

    lines.append(
        "int32_t tr_npc_drops_id(int row)\n"
        "{\n"
        "    if (!tr_npc_drops_row_ok(row))\n"
        "        return 0;\n"
        "    return k_id[row];\n"
        "}\n\n"
        "int tr_npc_drops_rules_count(int row)\n"
        "{\n"
        "    if (!tr_npc_drops_row_ok(row))\n"
        "        return 0;\n"
        "    return (int)k_rules_count[row];\n"
        "}\n\n"
        "int32_t tr_npc_drops_rules_at(int row, int i)\n"
        "{\n"
        "    if (!npc_drops_row_slot_ok(row, i, k_rules_count))\n"
        "        return -1;\n"
        "    return k_rules_pool[k_rules_off[row] + (uint32_t)i];\n"
        "}\n\n"
        "int32_t tr_npc_drops_rule_parent(int rule)\n"
        "{\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return -1;\n"
        "    return k_parent[rule];\n"
        "}\n\n"
        "int tr_npc_drops_rule_children_count(int rule)\n"
        "{\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    return (int)k_child_count[rule];\n"
        "}\n\n"
        "int32_t tr_npc_drops_rule_child_at(int rule, int i)\n"
        "{\n"
        "    if (!npc_drops_rule_slot_ok(rule, i, k_child_count))\n"
        "        return -1;\n"
        "    return k_child_pool[k_child_off[rule] + (uint32_t)i];\n"
        "}\n\n"
        "int tr_npc_drops_known_key_count(void)\n"
        "{\n"
        "    return TR_NPC_DROPS_K_COUNT;\n"
        "}\n\n"
        "const char *tr_npc_drops_known_key_at(int k)\n"
        "{\n"
        "    if (k < 0 || k >= TR_NPC_DROPS_K_COUNT)\n"
        "        return 0;\n"
        "    return npc_drops_str(k_key_sid[k]);\n"
        "}\n\n"
        "int tr_npc_drops_rule_has(int rule, int k)\n"
        "{\n"
        "    if (!tr_npc_drops_rule_ok(rule) || k < 0 || k >= TR_NPC_DROPS_K_COUNT)\n"
        "        return 0;\n"
        "    return (int)((k_present[rule] >> (unsigned)k) & 1u);\n"
        "}\n\n"
        "const char *tr_npc_drops_rule_class(int rule)\n"
        "{\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    return npc_drops_str(k_class_sid[rule]);\n"
        "}\n\n"
        "int tr_npc_drops_rule_cycle(int rule)\n"
        "{\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    return (int)k_cycle[rule];\n"
        "}\n\n"
    )

    for key in INT_KEYS:
        fn = ident(key)
        lines.append(
            "int32_t tr_npc_drops_rule_%s(int rule)\n"
            "{\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    return k_%s[rule];\n"
            "}\n\n" % (fn, fn)
        )

    lines.append(
        "int tr_npc_drops_rule_drop_ids_count(int rule)\n"
        "{\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    return (int)k_drop_ids_count[rule];\n"
        "}\n\n"
        "int32_t tr_npc_drops_rule_drop_ids_at(int rule, int i)\n"
        "{\n"
        "    if (!npc_drops_rule_slot_ok(rule, i, k_drop_ids_count))\n"
        "        return 0;\n"
        "    return k_drop_ids_pool[k_drop_ids_off[rule] + (uint32_t)i];\n"
        "}\n\n"
        "int tr_npc_drops_rule_chained_count(int rule)\n"
        "{\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    return (int)k_chained_count[rule];\n"
        "}\n\n"
        "int tr_npc_drops_rule_chained_hide_loot_report(int rule, int i)\n"
        "{\n"
        "    if (!npc_drops_rule_slot_ok(rule, i, k_chained_count))\n"
        "        return 0;\n"
        "    return (int)k_chain_hide[k_chained_off[rule] + (uint32_t)i];\n"
        "}\n\n"
        "const char *tr_npc_drops_rule_chained_kind(int rule, int i)\n"
        "{\n"
        "    uint32_t sid;\n"
        "    if (!npc_drops_rule_slot_ok(rule, i, k_chained_count))\n"
        "        return 0;\n"
        "    sid = k_chain_kind_sid[k_chained_off[rule] + (uint32_t)i];\n"
        "    return npc_drops_str(sid);\n"
        "}\n\n"
        "int32_t tr_npc_drops_rule_chained_rule(int rule, int i)\n"
        "{\n"
        "    if (!npc_drops_rule_slot_ok(rule, i, k_chained_count))\n"
        "        return -1;\n"
        "    return k_chain_rule[k_chained_off[rule] + (uint32_t)i];\n"
        "}\n\n"
        "int tr_npc_drops_rule_options_count(int rule)\n"
        "{\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    return (int)k_options_count[rule];\n"
        "}\n\n"
        "int32_t tr_npc_drops_rule_options_at(int rule, int i)\n"
        "{\n"
        "    if (!npc_drops_rule_slot_ok(rule, i, k_options_count))\n"
        "        return -1;\n"
        "    return k_options_pool[k_options_off[rule] + (uint32_t)i];\n"
        "}\n\n"
    )

    for key in NESTED_KEYS:
        fn = ident(key)
        lines.append(
            "int32_t tr_npc_drops_rule_%s(int rule)\n"
            "{\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return -1;\n"
            "    return k_%s[rule];\n"
            "}\n\n" % (fn, fn)
        )

    def emit_cond_accessors(prefix: str, array: str) -> None:
        lines.append(
            "int %s_is_null(int rule)\n"
            "{\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 1;\n"
            "    return %s[rule] == %d;\n"
            "}\n\n" % (prefix, array, COND_NULL)
        )
        # dummy_condition is never JSON null; still emit is_null only for condition.
        lines.append(
            "const char *%s_class(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return npc_drops_str(k_cond_class_sid[c]);\n"
            "}\n\n"
            "const char *%s_description(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return npc_drops_str(k_cond_desc_sid[c]);\n"
            "}\n\n"
            "int %s_has_needed_name(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return (int)k_cond_has_needed_name[c];\n"
            "}\n\n"
            "const char *%s_needed_name(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    if (!k_cond_has_needed_name[c])\n"
            "        return 0;\n"
            "    return npc_drops_str(k_cond_needed_name_sid[c]);\n"
            "}\n\n"
            "int %s_has_needed_wave(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return (int)k_cond_has_needed_wave[c];\n"
            "}\n\n"
            "int32_t %s_needed_wave(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return k_cond_needed_wave[c];\n"
            "}\n\n"
            % (prefix, array, prefix, array, prefix, array, prefix, array, prefix, array, prefix, array)
        )

    emit_cond_accessors("tr_npc_drops_rule_condition", "k_condition")
    # dummy_condition has no is_null in the public header besides unused; emit
    # the field accessors only (never JSON null in the dump).
    lines.append(
        "const char *tr_npc_drops_rule_dummy_condition_class(int rule)\n"
        "{\n"
        "    int32_t c;\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    c = k_dummy_condition[rule];\n"
        "    if (!npc_drops_cond_ok(c))\n"
        "        return 0;\n"
        "    return npc_drops_str(k_cond_class_sid[c]);\n"
        "}\n\n"
        "const char *tr_npc_drops_rule_dummy_condition_description(int rule)\n"
        "{\n"
        "    int32_t c;\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    c = k_dummy_condition[rule];\n"
        "    if (!npc_drops_cond_ok(c))\n"
        "        return 0;\n"
        "    return npc_drops_str(k_cond_desc_sid[c]);\n"
        "}\n\n"
        "int tr_npc_drops_rule_dummy_condition_has_needed_name(int rule)\n"
        "{\n"
        "    int32_t c;\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    c = k_dummy_condition[rule];\n"
        "    if (!npc_drops_cond_ok(c))\n"
        "        return 0;\n"
        "    return (int)k_cond_has_needed_name[c];\n"
        "}\n\n"
        "const char *tr_npc_drops_rule_dummy_condition_needed_name(int rule)\n"
        "{\n"
        "    int32_t c;\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    c = k_dummy_condition[rule];\n"
        "    if (!npc_drops_cond_ok(c))\n"
        "        return 0;\n"
        "    if (!k_cond_has_needed_name[c])\n"
        "        return 0;\n"
        "    return npc_drops_str(k_cond_needed_name_sid[c]);\n"
        "}\n\n"
        "int tr_npc_drops_rule_dummy_condition_has_needed_wave(int rule)\n"
        "{\n"
        "    int32_t c;\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    c = k_dummy_condition[rule];\n"
        "    if (!npc_drops_cond_ok(c))\n"
        "        return 0;\n"
        "    return (int)k_cond_has_needed_wave[c];\n"
        "}\n\n"
        "int32_t tr_npc_drops_rule_dummy_condition_needed_wave(int rule)\n"
        "{\n"
        "    int32_t c;\n"
        "    if (!tr_npc_drops_rule_ok(rule))\n"
        "        return 0;\n"
        "    c = k_dummy_condition[rule];\n"
        "    if (!npc_drops_cond_ok(c))\n"
        "        return 0;\n"
        "    return k_cond_needed_wave[c];\n"
        "}\n\n"
    )

    lines.append("_Static_assert(TR_NPC_DROPS_COUNT == %d, \"TR_NPC_DROPS_COUNT\");\n" % n_rows)
    lines.append("_Static_assert(TR_NPC_DROPS_RULE_COUNT == %d, \"TR_NPC_DROPS_RULE_COUNT\");\n" % n_rules)
    lines.append(
        "_Static_assert(TR_NPC_DROPS_CONDITION_COUNT == %d, \"TR_NPC_DROPS_CONDITION_COUNT\");\n" % n_conds
    )
    lines.append("_Static_assert(TR_NPC_DROPS_K_COUNT == %d, \"TR_NPC_DROPS_K_COUNT\");\n" % len(RULE_KEYS))
    return "".join(lines)


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description="Generate C npc_drops table from oracle dump")
    p.add_argument("--dump", type=Path, default=DEFAULT_DUMP)
    p.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    p.add_argument("--header", type=Path, default=DEFAULT_HEADER)
    p.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    args = p.parse_args(argv)

    if not args.dump.is_file():
        fail("dump missing: " + str(args.dump))
    if not args.manifest.is_file():
        fail("manifest missing: " + str(args.manifest))

    digest = sha256_file(args.dump)
    rows = load_rows(args.dump)
    n = len(rows)

    man = json.loads(args.manifest.read_text(encoding="utf-8"))
    try:
        info = man["tables"]["npc_drops"]
    except (KeyError, TypeError):
        fail("manifest has no tables.npc_drops")
    if int(info["rows"]) != n:
        fail("row count dump=%d manifest=%s" % (n, info["rows"]))
    if str(info["sha256"]) != digest:
        fail("sha256 dump=%s manifest=%s" % (digest, info["sha256"]))

    key_order = list(rows[0].keys())
    if key_order != sorted(key_order):
        fail("dump keys are not sorted: " + ",".join(key_order))
    if key_order != ["id", "rules"]:
        fail("dump keys are %s, want id,rules" % ",".join(key_order))
    for i, row in enumerate(rows):
        if list(row.keys()) != key_order:
            fail("row %d key order differs" % i)

    for k in SKIPPED:
        if k not in key_order:
            fail("SKIPPED field %s is not in the dump" % k)

    flat = Flatten()
    flat.ingest(rows)
    flat.self_check(rows)

    strtab = StrTab()
    for key in RULE_KEYS:
        strtab.add(key)
    for rec in flat.rules:
        strtab.add(rec.class_s)
        for _hide, kind, _child in rec.chained:
            strtab.add(kind)
    for cond in flat.conds:
        strtab.add(cond.class_s)
        strtab.add(cond.description)
        if cond.needed_name is not None:
            strtab.add(cond.needed_name)

    str_blob, str_off = strtab.blob()
    header = emit_header(n, len(flat.rules), len(flat.conds), digest)
    source = emit_source(flat, strtab, str_blob, str_off)
    write_if_changed(args.header, header)
    write_if_changed(args.source, source)
    print(
        "PASS gen_npc_drops rows=%d rules=%d conditions=%d sha256=%s header=%s source=%s"
        % (n, len(flat.rules), len(flat.conds), digest, args.header, args.source)
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
