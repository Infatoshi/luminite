#!/usr/bin/env python3
"""Generate hellstone item_sets C tables from the oracle dump."""

from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

from gen_common import NOBJ, OBJ, add_common_args, generate
import os as _os
LUMINITE_ROOT = _os.environ.get("LUMINITE_ROOT") or _os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "../../.."))

DEFAULT_DUMP = LUMINITE_ROOT + "/out/cs/tables/dump_world/item_sets.jsonl"

# Fields the generator cannot represent with gen_common column kinds.
SKIPPED: dict[str, str] = {
    "DrinkParticleColors": (
        "list of Color objects {a,b,g,packed,r}; gen_common has no list_obj, "
        "and packed exceeds int32_t"
    ),
    "FoodParticleColors": (
        "list of Color objects {a,b,g,packed,r}; gen_common has no list_obj, "
        "and packed exceeds int32_t"
    ),
    "flowerPacketInfo": (
        "nullable FlowerPacketInfo whose styles_on_* fields are int lists; "
        "gen_common object fields cannot be lists"
    ),
}


def patch_obj_float_bits_names(c_path: Path, gen) -> str:
    """gen_common declares object f32/f64 accessors as {fn}_bits but defines {fn}.

    Rename the C definitions so they match the header and dump printer.
    """
    text = c_path.read_text(encoding="utf-8")
    for spec in gen.specs:
        if spec["kind"] not in (OBJ, NOBJ):
            continue
        for field in spec["obj_fields"]:
            if field["kind"] not in ("f32", "f64"):
                continue
            ff = gen.fn(spec["ident"], field["ident"])
            old = ff + "(int32_t id)"
            new = ff + "_bits(int32_t id)"
            if new in text:
                continue  # gen_common already emits the _bits definition
            if old not in text:
                print("FAIL gen_item_sets: missing accessor " + old, file=sys.stderr)
                raise SystemExit(1)
            text = text.replace(old, new)
    return text


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate item_sets C tables")
    add_common_args(parser, "item_sets", DEFAULT_DUMP)
    args = parser.parse_args(argv)
    dump = Path(args.dump)
    if not dump.is_file():
        print("FAIL gen_item_sets: dump not found: " + str(dump), file=sys.stderr)
        return 1
    # generate() writes the unpatched .c first; keep the file's bytes and
    # mtime when the patched result is unchanged, so make does not relink
    # every tick test binary.
    c_path = Path(args.out_c)
    orig = c_path.read_text(encoding="utf-8") if c_path.is_file() else None
    orig_st = c_path.stat() if orig is not None else None
    gen = generate(
        table="item_sets",
        dump=dump,
        skipped=SKIPPED,
        out_c=args.out_c,
        out_h=args.out_h,
        out_dump=args.out_dump,
    )
    text = patch_obj_float_bits_names(c_path, gen)
    c_path.write_text(text, encoding="utf-8")
    if orig is not None and orig_st is not None and text == orig:
        os.utime(c_path, ns=(orig_st.st_atime_ns, orig_st.st_mtime_ns))
    print(
        "generated item_sets rows=%d sha256=%s c=%s h=%s dump=%s skipped=%s"
        % (
            gen.n,
            gen.sha,
            args.out_c,
            args.out_h,
            args.out_dump,
            ",".join(sorted(SKIPPED)) if SKIPPED else "-",
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
