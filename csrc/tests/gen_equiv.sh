#!/usr/bin/env bash
# Equivalence gate for the C generators: regenerate into a temp dir and
# compare byte-for-byte with the tracked outputs.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$(pwd)
OUT=${1:-$ROOT/../out/csrc}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
D=$(cd "$ROOT/../out/cs/tables" && pwd)
fail=0
check() {
  if cmp -s "$1" "$2"; then
    printf 'SAME %s\n' "$2"
  else
    printf 'DIFF %s\n' "$2"
    fail=1
  fi
}
"$OUT/genflat" tile-solid --dump "$D/dump_world/tile_sets.jsonl" --out-dir "$TMP" >/dev/null
check "$TMP/tile_solid.inc" "$ROOT/sim/collision/tile_solid.inc"
check "$TMP/tile_solid_top.inc" "$ROOT/sim/collision/tile_solid_top.inc"
"$OUT/genflat" collision-tile-tables --dump "$D/dump_world/tile_sets.jsonl" --out "$TMP/collision_tile_tables.inc" >/dev/null
check "$TMP/collision_tile_tables.inc" "$ROOT/sim/collision/collision_tile_tables.inc"
"$OUT/genflat" tile-query-fuzz --dump "$D/dump_world/tile_sets.jsonl" --out "$TMP/tile_query_fuzz_platforms.inc" >/dev/null
check "$TMP/tile_query_fuzz_platforms.inc" "$ROOT/sim/worldgen/tile_query_fuzz_platforms.inc"
"$OUT/gen_npc_helper" --dump "$D/dump_world/npc_sets.jsonl" --out "$TMP/npc_helper_sets.inc" >/dev/null
check "$TMP/npc_helper_sets.inc" "$ROOT/sim/sim/npc_helper_sets.inc"
"$OUT/gen_player_helper" --items "$D/dump_entities/item_defaults.jsonl" --sets "$D/dump_world/item_sets.jsonl" \
  --ammo "$ROOT/../oracle/decompiled/src/tModLoader/Terraria/ID/AmmoID.cs" \
  --ammo-tml "$ROOT/../oracle/decompiled/src/tModLoader/Terraria/ID/AmmoID.TML.cs" \
  --out "$TMP/player_helper_tables.inc" >/dev/null
check "$TMP/player_helper_tables.inc" "$ROOT/sim/sim/player_helper_tables.inc"
exit $fail
