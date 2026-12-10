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
DECOMP="$ROOT/../oracle/decompiled/src/tModLoader/Terraria"
"$OUT/gen_small_tables" drink-colors --itemid "$DECOMP/ID/ItemID.cs" --out "$TMP/drink_colors.inc"
check "$TMP/drink_colors.inc" "$ROOT/sim/player/drink_colors.inc"
"$OUT/gen_small_tables" npc-names --npcid "$DECOMP/ID/NPCID.cs" --lang "$DECOMP/Lang.cs" \
  --json "$DECOMP/Localization/Content/en-US/NPCs.json" --out "$TMP/npc_names.inc"
check "$TMP/npc_names.inc" "$ROOT/sim/player/npc_names.inc"
"$OUT/gen_small_tables" proj-names --id "$DECOMP/ID/ProjectileID.cs" \
  --json "$DECOMP/Localization/Content/en-US/Projectiles.json" --out "$TMP/proj_names.inc"
check "$TMP/proj_names.inc" "$ROOT/sim/player/proj_names.inc"
"$OUT/gen_small_tables" npc-credit-ids --npcid "$DECOMP/ID/NPCID.cs" \
  --samples "$DECOMP/ID/ContentSamples.cs" --out "$TMP/npc_credit_ids.inc"
check "$TMP/npc_credit_ids.inc" "$ROOT/sim/npc/npc_credit_ids.inc"
if [ -r "$ROOT/../out/hellstone/assets/asset_meta.jsonl" ] && [ -r "$ROOT/../out/cs/release_extras/manifest.jsonl" ]; then
  "$OUT/gen_small_tables" texture-sizes --asset-meta "$ROOT/../out/hellstone/assets/asset_meta.jsonl" \
    --itemid "$DECOMP/ID/ItemID.cs" --manifest "$ROOT/../out/cs/release_extras/manifest.jsonl" --out "$TMP/texture_sizes.c"
  check "$TMP/texture_sizes.c" "$ROOT/sim/tables/texture_sizes.c"
fi
"$OUT/gen_small_tables" mount-data --dump "$D/dump_mount/mount_data.jsonl" --out "$TMP/mount_data.inc"
check "$TMP/mount_data.inc" "$ROOT/sim/player/mount_data.inc"
for t in tile_sets wall_sets npc_sets proj_sets item_sets; do
  "$OUT/gentable" --table "$t" --dump "$D/dump_world/$t.jsonl" \
    --out-c "$TMP/$t.c" --out-h "$TMP/$t.h" --out-dump "$TMP/tables_${t}_dump.c" >/dev/null
  check "$TMP/$t.h" "$ROOT/include/terraria/tables/$t.h"
  check "$TMP/$t.c" "$ROOT/sim/tables/$t.c"
  check "$TMP/tables_${t}_dump.c" "$ROOT/tests/tables_${t}_dump.c"
done
"$OUT/gen_tod_buff_prefix" tile-object-data --dump "$D/dump_tile_object/tile_object_data.jsonl" \
  --out-c "$TMP/tile_object_data.c" --out-h "$TMP/tile_object_data.h"
check "$TMP/tile_object_data.h" "$ROOT/include/terraria/tables/tile_object_data.h"
check "$TMP/tile_object_data.c" "$ROOT/sim/tables/tile_object_data.c"
"$OUT/gen_tod_buff_prefix" buff --dump "$D/dump_entities/buff.jsonl" \
  --manifest "$D/dump_entities/manifest.json" --out-c "$TMP/buff.c" --out-h "$TMP/buff.h"
check "$TMP/buff.h" "$ROOT/include/terraria/tables/buff.h"
check "$TMP/buff.c" "$ROOT/sim/tables/buff.c"
"$OUT/gen_tod_buff_prefix" prefix --dump "$D/dump_entities/prefix.jsonl" \
  --manifest "$D/dump_entities/manifest.json" --out-c "$TMP/prefix.c" --out-h "$TMP/prefix.h"
check "$TMP/prefix.h" "$ROOT/include/terraria/tables/prefix.h"
check "$TMP/prefix.c" "$ROOT/sim/tables/prefix.c"
exit $fail
