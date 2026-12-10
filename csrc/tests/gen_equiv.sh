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
"$OUT/gen_world_tables" recipes --dump "$D/dump_world_0098/recipes.jsonl" \
  --manifest "$D/dump_world_0098/manifest.json" --out-c "$TMP/recipes.c" --out-h "$TMP/recipes.h" >/dev/null
check "$TMP/recipes.h" "$ROOT/include/terraria/tables/recipes.h"
check "$TMP/recipes.c" "$ROOT/sim/tables/recipes.c"
"$OUT/gen_world_tables" main-static --dump "$D/dump_world/main_static.jsonl" \
  --manifest "$D/dump_world/manifest.json" --out-c "$TMP/main_static.c" --out-h "$TMP/main_static.h" \
  --out-dump "$TMP/tables_main_static_dump.c" >/dev/null
check "$TMP/main_static.h" "$ROOT/include/terraria/tables/main_static.h"
check "$TMP/main_static.c" "$ROOT/sim/tables/main_static.c"
check "$TMP/tables_main_static_dump.c" "$ROOT/tests/tables_main_static_dump.c"
"$OUT/gen_world_tables" npc-drops --dump "$D/dump_world/npc_drops.jsonl" \
  --manifest "$D/dump_world/manifest.json" --out-c "$TMP/npc_drops.c" --out-h "$TMP/npc_drops.h" >/dev/null
check "$TMP/npc_drops.h" "$ROOT/include/terraria/tables/npc_drops.h"
check "$TMP/npc_drops.c" "$ROOT/sim/tables/npc_drops.c"
"$OUT/gen_proj_item" projectile-defaults --dump "$D/dump_entities/projectile_defaults.jsonl" \
  --manifest "$D/dump_entities/manifest.json" --out-c "$TMP/projectile_defaults.c" --out-h "$TMP/projectile_defaults.h" \
  --out-dump-c "$TMP/tables_projectile_defaults_dump.c" >/dev/null
check "$TMP/projectile_defaults.h" "$ROOT/include/terraria/tables/projectile_defaults.h"
check "$TMP/projectile_defaults.c" "$ROOT/sim/tables/projectile_defaults.c"
check "$TMP/tables_projectile_defaults_dump.c" "$ROOT/tests/tables_projectile_defaults_dump.c"
"$OUT/gen_proj_item" item-defaults --dump "$D/dump_entities/item_defaults.jsonl" \
  --manifest "$D/dump_entities/manifest.json" --out-c "$TMP/item_defaults.c" --out-h "$TMP/item_defaults.h" \
  --out-dump-c "$TMP/tables_item_defaults_dump.c" >/dev/null
check "$TMP/item_defaults.h" "$ROOT/include/terraria/tables/item_defaults.h"
check "$TMP/item_defaults.c" "$ROOT/sim/tables/item_defaults.c"
check "$TMP/tables_item_defaults_dump.c" "$ROOT/tests/tables_item_defaults_dump.c"
"$OUT/gen_shops_npc" shops --dump "$D/dump_world/shops.jsonl" \
  --manifest "$D/dump_world/manifest.json" --out-c "$TMP/shops.c" --out-h "$TMP/shops.h" \
  --out-dump "$TMP/tables_shops_dump.c" >/dev/null
check "$TMP/shops.h" "$ROOT/include/terraria/tables/shops.h"
check "$TMP/shops.c" "$ROOT/sim/tables/shops.c"
check "$TMP/tables_shops_dump.c" "$ROOT/tests/tables_shops_dump.c"
"$OUT/gen_shops_npc" npc-defaults --dump "$D/dump_entities/npc_defaults.jsonl" \
  --manifest "$D/dump_entities/manifest.json" --out-c "$TMP/npc_defaults.c" --out-h "$TMP/npc_defaults.h" \
  --out-dump "$TMP/tables_npc_defaults_dump.c" >/dev/null
check "$TMP/npc_defaults.h" "$ROOT/include/terraria/tables/npc_defaults.h"
check "$TMP/npc_defaults.c" "$ROOT/sim/tables/npc_defaults.c"
check "$TMP/tables_npc_defaults_dump.c" "$ROOT/tests/tables_npc_defaults_dump.c"
LAYOUT="$ROOT/sim/tick/tick_sim_layout.inc"
"$OUT/gen_light" set-back-color --cs "$DECOMP/Main.cs" --layout "$LAYOUT" --first-line 55115 --out "$TMP/set_back_color.inc"
check "$TMP/set_back_color.inc" "$ROOT/sim/tick/set_back_color.inc"
"$OUT/gen_light" proj-light --cs "$DECOMP/Projectile.cs" --layout "$LAYOUT" --out "$TMP/proj_light.inc"
check "$TMP/proj_light.inc" "$ROOT/sim/projectile/proj_light.inc"
"$OUT/gen_light" item-light --cs "$DECOMP/Item.cs" --layout "$LAYOUT" --out "$TMP/item_visual.inc"
check "$TMP/item_visual.inc" "$ROOT/sim/item/item_visual.inc"
"$OUT/gen_light" tile-light --cs "$DECOMP/Graphics/Light/TileLightScanner.cs" --layout "$LAYOUT" --out "$TMP/light_tiles.inc"
check "$TMP/light_tiles.inc" "$ROOT/sim/tick/light_tiles.inc"
WG_SCHEMA_BIN="/data/luminite/mnt/ids/af903067/schema-v2-20260827/schema-a/schema/luminite-checkpoint.schema.bin"
WG_PACKED="/data/luminite/mnt/ids/af903067/schema-v2-20260827/standard/capture-a/b000/sections"
if [ -r "$WG_SCHEMA_BIN" ] && [ -d "$WG_PACKED" ]; then
  mkdir -p "$TMP/wg"
  "$OUT/gen_wg_schema" "$ROOT/sim/worldgen/schema_map.json" "$WG_SCHEMA_BIN" "$TMP/wg" "$WG_PACKED" >/dev/null
  for f in schema_bind.inc schema_writable.inc schema_unobserved_writable.inc schema_invariant.inc; do
    check "$TMP/wg/$f" "$ROOT/sim/worldgen/$f"
  done
  "$OUT/gen_wg_schema" selftest "$ROOT/sim/worldgen/schema_map.json" "$WG_SCHEMA_BIN" "$WG_PACKED" >/dev/null
fi
TICK_SCHEMA="/data/luminite/mnt/ids/b66262be/schema-v3/luminite-tick.schema.json"
TICK_PACK="/data/luminite/mnt/ids/b66262be/selftest-tick_codec/a/sections"
if [ -r "$TICK_SCHEMA" ] && [ -d "$TICK_PACK" ]; then
  mkdir -p "$TMP/ts" "$TMP/tsim"
  "$OUT/gen_tick_schema" "$TICK_SCHEMA" "$TMP/ts" "$TICK_PACK" >/dev/null
  for f in tick_schema_header.inc tick_schema_fields.inc tick_schema_layouts.inc; do
    check "$TMP/ts/$f" "$ROOT/sim/tick/$f"
  done
  "$OUT/gen_tick_schema" selftest "$TICK_SCHEMA" "$TICK_PACK" >/dev/null
  "$OUT/gen_tick_sim" "$TICK_SCHEMA" "$TMP/tsim" "$TICK_PACK" >/dev/null
  for f in tick_sim_layout.inc tick_sim_bind.inc; do
    check "$TMP/tsim/$f" "$ROOT/sim/tick/$f"
  done
  "$OUT/gen_tick_sim" selftest "$TICK_SCHEMA" "$TICK_PACK" >/dev/null
fi
exit $fail
