#!/usr/bin/env bash
set -u

if [[ $# -ne 2 ]]; then
    echo "usage: run_tests_parallel.sh OUT JOBS" >&2
    exit 2
fi

out=$(realpath "$1")
jobs=$2
hellstone=$(pwd)
root=$(realpath ..)
run_dir=$(mktemp -d "$out/test-run.XXXXXX")

if [[ ! $jobs =~ ^[1-9][0-9]*$ ]]; then
    echo "FAIL TEST_JOBS must be a positive integer" >&2
    exit 2
fi

fail=0
got=$($out/world_empty_dump 100 50)
if [[ $got == 5b7351ad0f814fe5 ]]; then
    echo "PASS world_empty 100x50 $got"
else
    echo "FAIL world_empty 100x50 got=$got want=5b7351ad0f814fe5"
    fail=1
fi
got=$($out/worldgen_pass_dump 12345 0 4200 1200)
if [[ $got == 7fd4bed929ce8365 ]]; then
    echo "PASS worldgen pass0 s12345 $got"
else
    echo "FAIL worldgen pass0 s12345 got=$got want=7fd4bed929ce8365"
    fail=1
fi

cases=(
    "tile_store|hellstone|tile_store_test"
    "numeric|hellstone|numeric_test"
    "collision_tile|hellstone|collision_tile_test"
    "collision_query|hellstone|collision_query_test"
    "sim_pool|hellstone|sim_pool_test"
    "checkpoint|hellstone|checkpoint_test"
    "worldgen_driver|hellstone|worldgen_driver_test"
    "terrain_dunes|hellstone|terrain_dunes_test"
    "worldgen_accept|hellstone|worldgen_accept_test"
    "worldgen_ocean_sand|hellstone|worldgen_ocean_sand_test"
    "worldgen_dirt_wall_backgrounds|hellstone|worldgen_dirt_wall_backgrounds_test"
    "worldgen_sand_patches|hellstone|worldgen_sand_patches_test"
    "worldgen_terrain_runners|hellstone|worldgen_terrain_runners_test"
    "worldgen_passes_008_010|hellstone|worldgen_passes_008_010_test"
    "worldgen_passes_011_013|hellstone|worldgen_passes_011_013_test"
    "worldgen_cave_tunnels|hellstone|worldgen_cave_tunnels_test"
    "worldgen_pass_014_surface_caves|hellstone|worldgen_pass_014_surface_caves_test"
    "worldgen_state|hellstone|worldgen_state_test"
    "worldgen_pass_015_support|hellstone|worldgen_pass_015_support_test"
    "worldgen_pass_015_wavy_caves|hellstone|worldgen_pass_015_wavy_caves_test"
    "unified_random_large_range|hellstone|unified_random_large_range_test"
    "worldgen_pass_016_generate_ice_biome|hellstone|worldgen_pass_016_generate_ice_biome_test"
    "worldgen_pass_017_grass|hellstone|worldgen_pass_017_grass_test"
    "worldgen_pass_018_jungle|hellstone|worldgen_pass_018_jungle_test"
    "worldgen_mud_wall_runner|hellstone|worldgen_mud_wall_runner_test"
    "worldgen_spread_grass|hellstone|worldgen_spread_grass_test"
    "worldgen_tile_query|hellstone|worldgen_tile_query"
    "worldgen_tile_clumps|hellstone|worldgen_tile_clumps_test"
    "worldgen_pass_019_mud_caves_grass|hellstone|worldgen_pass_019_mud_caves_grass_test"
    "fast_random|hellstone|fast_random_test"
    "worldgen_desert_work|root|worldgen_desert_work_test"
    "worldgen_tile_core|hellstone|worldgen_tile_core_test"
    "worldgen_shapes|root|worldgen_shapes_test"
    "worldgen_actions|hellstone|worldgen_actions_test"
    "worldgen_desert_surface|root|worldgen_desert_surface_test"
    "worldgen_desert_hive|root|worldgen_desert_hive_test"
    "worldgen_desert_biome|root|worldgen_desert_biome_test"
    "worldgen_pass_020_full_desert|root|worldgen_pass_020_full_desert_test"
    "worldgen_check_3x2|hellstone|worldgen_check_3x2_test"
    "worldgen_pass_020_trace_golden|hellstone|worldgen_pass_020_trace_golden_test"
    "worldgen_island_state|root|worldgen_island_state_test"
    "worldgen_cloud_islands|root|worldgen_cloud_islands_test"
    "worldgen_pass_021_floating_islands|root|worldgen_pass_021_floating_islands_test"
    "worldgen_shroom_patch|root|worldgen_shroom_patch_test"
    "worldgen_pass_022_mushroom_patches|root|worldgen_pass_022_mushroom_patches_test"
    "worldgen_pass_023_marble|root|worldgen_pass_023_marble_test"
    "worldgen_granite_pressure|hellstone|worldgen_granite_pressure_test"
    "worldgen_granite_biome|root|worldgen_granite_biome_test"
    "worldgen_pass_024_granite|root|worldgen_pass_024_granite_test"
    "worldgen_passes_025_026|hellstone|worldgen_passes_025_026_test"
    "worldgen_passes_027_028|hellstone|worldgen_passes_027_028_test"
    "worldgen_pass_031_lakes|hellstone|worldgen_pass_031_lakes_test"
    "worldgen_passes_033_046|hellstone|worldgen_passes_033_046_test"
    "worldgen_pass_035_beaches|root|worldgen_pass_035_beaches_test"
    "worldgen_pass_036_gems|root|worldgen_pass_036_gems_test"
    "worldgen_pass_037_gravitating_sand|root|worldgen_pass_037_gravitating_sand_test"
    "worldgen_pass_034_mountain_caves|root|worldgen_pass_034_mountain_caves_test"
    "worldgen_pass_038_ocean_caves|root|worldgen_pass_038_ocean_caves_test"
    "worldgen_pass_039_shimmer|root|worldgen_pass_039_shimmer_test"
    "worldgen_pass_029_underworld|root|worldgen_pass_029_underworld_test"
    "worldgen_pass_032_dungeon|root|worldgen_pass_032_dungeon_test"
    "worldgen_pass_030_corruption|root|worldgen_pass_030_corruption_test"
    "worldgen_pass_041_pyramids|root|worldgen_pass_041_pyramids_test"
    "worldgen_pass_043_living_trees|root|worldgen_pass_043_living_trees_test"
    "worldgen_pass_045_altars|root|worldgen_pass_045_altars_test"
    "worldgen_pass_047_jungle_temple|root|worldgen_pass_047_jungle_temple_test"
    "worldgen_pass_048_hives|root|worldgen_pass_048_hives_test"
    "worldgen_pass_049_jungle_chests|root|worldgen_pass_049_jungle_chests_test"
    "worldgen_pass_050_settle_liquids|root|worldgen_pass_050_settle_liquids_test"
    "worldgen_pass_051_remove_water_from_sand|root|worldgen_pass_051_remove_water_from_sand_test"
    "worldgen_pass_054_smooth_world|root|worldgen_pass_054_smooth_world_test"
    "worldgen_pass_055_waterfalls|root|worldgen_pass_055_waterfalls_test"
    "worldgen_pass_056_ice|root|worldgen_pass_056_ice_test"
    "worldgen_pass_060_buried_chests|root|worldgen_pass_060_buried_chests_test"
    "worldgen_pass_052_oasis|root|worldgen_pass_052_oasis_test"
    "worldgen_pass_053_shell_piles|root|worldgen_pass_053_shell_piles_test"
    "worldgen_pass_061_surface_chests|root|worldgen_pass_061_surface_chests_test"
    "worldgen_pass_062_jungle_chests_placement|root|worldgen_pass_062_jungle_chests_placement_test"
    "worldgen_pass_063_water_chests|root|worldgen_pass_063_water_chests_test"
    "worldgen_pass_064_spider_caves|root|worldgen_pass_064_spider_caves_test"
    "worldgen_pass_066_moss|root|worldgen_pass_066_moss_test"
    "worldgen_pass_068_cave_walls|root|worldgen_pass_068_cave_walls_test"
    "worldgen_pass_070_floating_island_houses|root|worldgen_pass_070_floating_island_houses_test"
    "worldgen_pass_071_quick_cleanup|root|worldgen_pass_071_quick_cleanup_test"
    "worldgen_pass_072_pots|root|worldgen_pass_072_pots_test"
    "worldgen_pass_073_hellforge|root|worldgen_pass_073_hellforge_test"
    "worldgen_pass_074_spreading_grass|root|worldgen_pass_074_spreading_grass_test"
    "worldgen_pass_075_surface_ore_and_stone|root|worldgen_pass_075_surface_ore_and_stone_test"
    "worldgen_pass_076_place_fallen_log|root|worldgen_pass_076_place_fallen_log_test"
    "worldgen_pass_077_traps|root|worldgen_pass_077_traps_test"
    "worldgen_pass_078_piles|root|worldgen_pass_078_piles_test"
    "worldgen_pass_079_spawn_point|root|worldgen_pass_079_spawn_point_test"
    "worldgen_pass_080_grass_wall|root|worldgen_pass_080_grass_wall_test"
    "worldgen_pass_081_guide|root|worldgen_pass_081_guide_test"
    "worldgen_pass_082_sunflowers|root|worldgen_pass_082_sunflowers_test"
    "worldgen_pass_083_planting_trees|root|worldgen_pass_083_planting_trees_test"
    "worldgen_pass_084_herbs|root|worldgen_pass_084_herbs_test"
    "worldgen_pass_085_dye_plants|root|worldgen_pass_085_dye_plants_test"
    "worldgen_pass_086_webs_and_honey|root|worldgen_pass_086_webs_and_honey_test"
    "worldgen_pass_087_weeds|root|worldgen_pass_087_weeds_test"
    "worldgen_pass_088_glowing_mushrooms|root|worldgen_pass_088_glowing_mushrooms_test"
    "worldgen_pass_089_jungle_plants|root|worldgen_pass_089_jungle_plants_test"
    "worldgen_pass_090_vines|root|worldgen_pass_090_vines_test"
    "worldgen_pass_091_flowers|root|worldgen_pass_091_flowers_test"
    "worldgen_pass_093_gems_in_ice_biome|root|worldgen_pass_093_gems_in_ice_biome_test"
    "worldgen_pass_094_random_gems|root|worldgen_pass_094_random_gems_test"
    "worldgen_pass_095_moss_grass|root|worldgen_pass_095_moss_grass_test"
    "worldgen_pass_097_larva|root|worldgen_pass_097_larva_test"
    "worldgen_pass_098_settle_liquids_again|root|worldgen_pass_098_settle_liquids_again_test"
    "worldgen_pass_099_cactus_palm_coral|root|worldgen_pass_099_cactus_palm_coral_test"
    "worldgen_pass_100_tile_cleanup|root|worldgen_pass_100_tile_cleanup_test"
    "worldgen_pass_101_lihzahrd_altars|root|worldgen_pass_101_lihzahrd_altars_test"
    "worldgen_pass_102_micro_biomes|root|worldgen_pass_102_micro_biomes_test"
    "worldgen_pass_103_water_plants|root|worldgen_pass_103_water_plants_test"
    "worldgen_pass_104_stalac|root|worldgen_pass_104_stalac_test"
    "worldgen_pass_105_remove_broken_traps|root|worldgen_pass_105_remove_broken_traps_test"
    "worldgen_pass_106_final_cleanup|root|worldgen_pass_106_final_cleanup_test"
    "worldgen_pass_057_wall_variety|root|worldgen_pass_057_wall_variety_test"
    "worldgen_pass_058_life_crystals|root|worldgen_pass_058_life_crystals_test"
    "worldgen_pass_059_statues|root|worldgen_pass_059_statues_test"
    "worldgen_pass_065_gem_caves|root|worldgen_pass_065_gem_caves_test"
    "worldgen_pass_067_temple|root|worldgen_pass_067_temple_test"
    "worldgen_pass_069_jungle_trees|root|worldgen_pass_069_jungle_trees_test"
    "worldgen_audit_registered|hellstone|worldgen_audit_registered_test"
    "worldgen_grow_tree|root|worldgen_grow_tree_test"
    "worldgen_chasm_runner|root|worldgen_chasm_runner_test"
    "worldgen_place_3x2|root|worldgen_place_3x2_test"
    "worldgen_crim_biome|root|worldgen_crim_biome_test"
    "worldgen_dungeon_geometry|root|worldgen_dungeon_geometry_test"
    "worldgen_buried_chest|root|worldgen_buried_chest_test"
    "worldgen_dungeon_furniture|root|worldgen_dungeon_furniture_test"
    "worldgen_tile_rules|hellstone|worldgen_tile_rules_test"
    "worldgen_queries|hellstone|worldgen_queries_test"
    "worldgen_tunnels|hellstone|worldgen_tunnels_test"
    "worldgen_mount_caves|hellstone|worldgen_mount_caves_test"
    "dirt_rock_wall_runner|hellstone|dirt_rock_wall_runner_test"
    "wood_tree_walls|hellstone|wood_tree_walls_test"
    "muds_walls_in_jungle|hellstone|muds_walls_in_jungle_test"
    "wall_frame|hellstone|wall_frame_test"
    "place_wall|hellstone|place_wall_test"
    "worldgen_mushrooms|hellstone|worldgen_accept_ov_OV-PASS-092"
    "player_helper|hellstone|player_helper_test"
    "tables_item_defaults|hellstone|tables_item_defaults_test"
    "tables_wall_sets|hellstone|tables_wall_sets_test"
    "tables_tile_sets|hellstone|tables_tile_sets_test"
    "tables_npc_defaults|hellstone|tables_npc_defaults_test"
    "tables_prefix|hellstone|tables_prefix_test"
    "tables_buff|hellstone|tables_buff_test"
    "npc_helper|hellstone|npc_helper_test"
    "tables_projectile_defaults|hellstone|tables_projectile_defaults_test"
    "tables_recipes|hellstone|tables_recipes_test"
    "tables_npc_drops|hellstone|tables_npc_drops_test"
    "tables_shops|hellstone|tables_shops_test"
    "tables_main_static|hellstone|tables_main_static_test"
    "tables_proj_sets|hellstone|tables_proj_sets_test"
    "tables_item_sets|hellstone|tables_item_sets_test"
    "tables_npc_sets|hellstone|tables_npc_sets_test"
    "tile_query_fuzz|hellstone|tile_query_fuzz_test"
    "tick_driver|hellstone|tick_driver_test"
    "tick_checkpoint|hellstone|tick_checkpoint_test"
    "tick_sim|hellstone|tick_sim_test"
    "npc_style0|hellstone|npc_style0_test"
    "npc_style1|hellstone|npc_style1_test"
    "npc_style2|hellstone|npc_style2_test"
    "npc_style3|hellstone|npc_style3_test"
    "npc_style5|hellstone|npc_style5_test"
    "npc_style6|hellstone|npc_style6_test"
    "npc_style7|hellstone|npc_style7_test"
    "npc_style8|hellstone|npc_style8_test"
    "npc_style9|hellstone|npc_style9_test"
    "npc_style10|hellstone|npc_style10_test"
    "npc_style13|hellstone|npc_style13_test"
    "npc_style14|hellstone|npc_style14_test"
    "npc_style16|hellstone|npc_style16_test"
    "npc_style17|hellstone|npc_style17_test"
    "npc_style18|hellstone|npc_style18_test"
    "npc_style19|hellstone|npc_style19_test"
    "npc_style20|hellstone|npc_style20_test"
    "npc_style21|hellstone|npc_style21_test"
    "npc_style22|hellstone|npc_style22_test"
    "npc_style23|hellstone|npc_style23_test"
    "npc_style24|hellstone|npc_style24_test"
    "npc_style25|hellstone|npc_style25_test"
    "npc_style26|hellstone|npc_style26_test"
    "npc_style38|hellstone|npc_style38_test"
    "npc_style39|hellstone|npc_style39_test"
    "npc_style40|hellstone|npc_style40_test"
    "npc_style41|hellstone|npc_style41_test"
    "npc_style44|hellstone|npc_style44_test"
    "npc_style50|hellstone|npc_style50_test"
    "npc_style64|hellstone|npc_style64_test"
    "npc_style65|hellstone|npc_style65_test"
    "npc_style66|hellstone|npc_style66_test"
    "npc_style67|hellstone|npc_style67_test"
    "npc_style68|hellstone|npc_style68_test"
    "npc_style74|hellstone|npc_style74_test"
    "npc_style85|hellstone|npc_style85_test"
    "npc_style103|hellstone|npc_style103_test"
    "npc_style107|hellstone|npc_style107_test"
    "npc_style108|hellstone|npc_style108_test"
    "npc_style109|hellstone|npc_style109_test"
    "npc_style111|hellstone|npc_style111_test"
    "npc_style112|hellstone|npc_style112_test"
    "npc_style113|hellstone|npc_style113_test"
    "npc_style114|hellstone|npc_style114_test"
    "npc_style115|hellstone|npc_style115_test"
    "npc_style116|hellstone|npc_style116_test"
    "npc_style118|hellstone|npc_style118_test"
    "npc_style119|hellstone|npc_style119_test"
    "npc_style122|hellstone|npc_style122_test"
    "npc_style125|hellstone|npc_style125_test"
    "npc_spawn|hellstone|npc_spawn_test"

    "player_movement|hellstone|player_movement_test"
    "player_buffs|hellstone|player_buffs_test"
    "item_update|hellstone|item_update_test"
    "update_world|hellstone|update_world_test"
    "projectile_update|hellstone|projectile_update_test"
    "proj_style1|hellstone|proj_style1_test"
    "proj_style2|hellstone|proj_style2_test"
    "proj_style3|hellstone|proj_style3_test"
    "proj_style4|hellstone|proj_style4_test"
    "proj_style5|hellstone|proj_style5_test"
    "proj_style6|hellstone|proj_style6_test"
    "proj_style7|hellstone|proj_style7_test"
    "proj_style8|hellstone|proj_style8_test"
    "proj_style9|hellstone|proj_style9_test"
    "proj_style11|hellstone|proj_style11_test"
    "proj_style12|hellstone|proj_style12_test"
    "proj_style13|hellstone|proj_style13_test"
    "proj_style14|hellstone|proj_style14_test"
    "proj_style15|hellstone|proj_style15_test"
    "proj_style16|hellstone|proj_style16_test"
    "proj_style17|hellstone|proj_style17_test"
    "proj_style18|hellstone|proj_style18_test"
    "proj_style19|hellstone|proj_style19_test"
    "proj_style20|hellstone|proj_style20_test"
    "proj_style21|hellstone|proj_style21_test"
    "proj_style22|hellstone|proj_style22_test"
    "proj_style23|hellstone|proj_style23_test"
    "proj_style24|hellstone|proj_style24_test"
    "proj_style25|hellstone|proj_style25_test"
    "proj_style26|hellstone|proj_style26_test"
    "proj_style27|hellstone|proj_style27_test"
    "proj_style28|hellstone|proj_style28_test"
    "proj_style29|hellstone|proj_style29_test"
    "proj_style30|hellstone|proj_style30_test"
    "proj_style31|hellstone|proj_style31_test"
    "proj_style32|hellstone|proj_style32_test"
    "proj_style33|hellstone|proj_style33_test"
    "proj_style34|hellstone|proj_style34_test"
    "proj_style35|hellstone|proj_style35_test"
    "proj_style36|hellstone|proj_style36_test"
    "proj_style40|hellstone|proj_style40_test"
    "proj_style41|hellstone|proj_style41_test"
    "proj_style42|hellstone|proj_style42_test"
    "proj_style44|hellstone|proj_style44_test"
    "proj_style45|hellstone|proj_style45_test"
    "proj_style46|hellstone|proj_style46_test"
    "proj_style48|hellstone|proj_style48_test"
    "proj_style50|hellstone|proj_style50_test"
    "proj_style53|hellstone|proj_style53_test"
    "proj_style62|hellstone|proj_style62_test"
    "proj_style75|hellstone|proj_style75_test"
    "proj_style84|hellstone|proj_style84_test"
    "proj_style99|hellstone|proj_style99_test"
    "proj_style113|hellstone|proj_style113_test"
    "proj_style124|hellstone|proj_style124_test"
    "proj_style161|hellstone|proj_style161_test"
)

run_case() {
    local spec=$1
    local label where binary cwd log
    IFS='|' read -r label where binary <<< "$spec"
    if [[ $where == root ]]; then cwd=$root; else cwd=$hellstone; fi
    log="$run_dir/$label.log"
    if (cd "$cwd" && "$out/$binary") >"$log" 2>&1; then
        printf '0\n' > "$run_dir/$label.rc"
    else
        printf '%s\n' "$?" > "$run_dir/$label.rc"
    fi
}

active=0
for spec in "${cases[@]}"; do
    run_case "$spec" &
    active=$((active + 1))
    if (( active >= jobs )); then
        wait -n
        active=$((active - 1))
    fi
done
wait

for spec in "${cases[@]}"; do
    IFS='|' read -r label _ _ <<< "$spec"
    rc=$(<"$run_dir/$label.rc")
    if [[ $rc == 0 ]]; then
        echo "PASS $label"
    else
        echo "FAIL $label rc=$rc log=$run_dir/$label.log"
        sed -n '1,240p' "$run_dir/$label.log"
        fail=1
    fi
done

if nm -u "$out/sim.o" | grep -Eq '[[:space:]](malloc|calloc|realloc|free)$'; then
    echo "FAIL sim object imports an allocator"
    fail=1
else
    echo "PASS sim no allocator imports"
fi

if (( fail == 0 )); then
    echo "PASS parallel test suite jobs=$jobs"
fi
exit "$fail"
