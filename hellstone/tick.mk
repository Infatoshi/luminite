# Format-3 tick checkpoint codec and type-B phase driver.
# Included by hellstone/Makefile. Do not edit hellstone/Makefile from this lane.

TICK_SCHEMA_JSON ?= $(LUMINITE_ROOT)/out/cs/tick/schema-v3/luminite-tick.schema.json
TICK_PACKED ?= $(LUMINITE_ROOT)/out/cs/tick/selftest-tick_codec/a/sections
TICK_FIXTURES ?= $(LUMINITE_ROOT)/out/cs/tick/selftest-tick_codec
TICK_GEN := src/tick/gen_tick_schema_inc.py
TICK_SIM_GEN := src/tick/gen_tick_sim_inc.py
TICK_SCHEMA_INC := src/tick/tick_schema_header.inc src/tick/tick_schema_fields.inc \
	src/tick/tick_schema_layouts.inc
TICK_SIM_INC := src/tick/tick_sim_layout.inc src/tick/tick_sim_bind.inc
TICK_CODEC_SRCS := src/tick/tick_schema.c src/tick/tick_checkpoint.c
TICK_DRIVER_SRCS := src/tick/tick_sim.c src/tick/tick_driver.c src/tick/phase_time.c \
	src/tick/phase_weather.c \
	src/tick/tick_in_world.c src/tick/tick_worldgen.c \
	src/tick/client_frame.c src/tick/client_frame_world.c src/tick/light.c src/tick/waterfall.c src/tick/client_skies.c src/rng/fast_random.c \
	src/item/item_update.c src/item/item_pickup.c src/item/item_new.c \
	src/item/prefix.c \
	src/item/item_liquids.c \
	src/world/update_world.c src/world/liquid.c src/world/tile_growth.c src/world/game_mode.c \
	src/world/hardmode_spread.c \
	src/world/hardmode_start.c \
	src/world/tile_frame.c \
	src/world/tile_fall.c \
	src/world/orb_smash.c \
	src/world/meteor.c \
	src/world/time_events.c \
	src/tick/dust_update.c \
	src/tick/ambient_wind.c \
	src/tick/tick_tile_dust.c \
	src/world/boss_night_spawn.c \
	src/world/invasion_start.c \
	src/world/wiring.c \
	src/world/town_npc.c \
	src/world/sandstorm.c \
	src/world/door.c \
	src/world/housing.c \
	src/world/tile_drops.c \
	src/world/pylon_system.c \
	src/world/coin_revenge.c
TICK_TILE_CORE_SRCS := src/worldgen/worldgen_tile_core.c \
	src/worldgen/pass_015_support.c src/worldgen/pass_085_dye_plants.c \
	src/worldgen/pass_089_jungle_plants.c \
	src/worldgen/wall_frame.c src/worldgen/worldgen_tile_rules.c \
	src/worldgen/check_3x2.c src/worldgen/grow_tree.c \
	src/worldgen/minecart_track.c src/worldgen/worldgen_water_plants.c \
	src/worldgen/worldgen_convert.c
NPC_TICK_SRCS := src/npc/npc_update.c src/npc/bestiary.c src/npc/find_frame.c src/npc/find_frame_styles.c src/npc/buffs.c src/npc/npc_shell.c src/npc/ai_style_000.c src/npc/ai_style_001.c src/npc/ai_style_002.c \
	src/npc/ai_style_004.c \
	src/npc/ai_style_003.c src/npc/ai_style_005.c src/npc/ai_style_006.c \
	src/npc/ai_style_007.c src/npc/town_attack.c src/npc/ai_style_008.c src/npc/ai_style_009.c \
	src/npc/ai_style_010.c \
	src/npc/ai_style_011.c \
	src/npc/ai_style_012.c \
	src/npc/ai_style_015.c \
	src/npc/ai_style_013.c src/npc/ai_style_014.c src/npc/ai_style_016.c \
	src/npc/ai_style_017.c src/npc/ai_style_018.c src/npc/ai_style_019.c \
	src/npc/ai_style_020.c \
	src/npc/ai_style_021.c \
	src/npc/ai_style_022.c src/npc/ai_style_023.c src/npc/ai_style_024.c \
	src/npc/ai_style_027.c \
	src/npc/ai_style_028.c \
	src/npc/ai_style_029.c \
	src/npc/ai_style_030.c \
	src/npc/ai_style_031.c \
src/npc/ai_style_025.c src/npc/ai_style_026.c src/npc/ai_style_032.c src/npc/ai_style_033.c src/npc/ai_style_034.c src/npc/ai_style_035.c src/npc/ai_style_036.c src/npc/ai_style_037.c src/npc/ai_style_038.c \
	src/npc/ai_style_039.c src/npc/ai_style_040.c src/npc/ai_style_041.c \
	src/npc/ai_style_042.c \
	src/npc/ai_style_043.c \
src/npc/ai_style_044.c src/npc/ai_style_045.c src/npc/ai_style_046.c src/npc/ai_style_047.c src/npc/ai_style_048.c src/npc/ai_style_049.c src/npc/ai_style_050.c \
	src/npc/ai_style_051.c \
	src/npc/ai_style_052.c \
	src/npc/ai_style_053.c \
	src/npc/ai_style_054.c \
	src/npc/ai_style_055.c \
	src/npc/ai_style_056.c \
	src/npc/ai_style_057.c \
	src/npc/ai_style_058.c \
	src/npc/ai_style_059.c \
	src/npc/ai_style_060.c \
	src/npc/ai_style_061.c \
	src/npc/ai_style_062.c \
	src/npc/ai_style_063.c \
	src/npc/ai_style_064.c src/npc/ai_style_065.c src/npc/ai_style_066.c \
src/npc/ai_style_067.c src/npc/ai_style_068.c src/npc/ai_style_069.c src/npc/ai_style_070.c src/npc/ai_style_071.c \
	src/npc/ai_style_072.c \
	src/npc/ai_style_073.c \
	src/npc/ai_style_074.c \
	src/npc/ai_style_075.c \
	src/npc/ai_style_076.c \
	src/npc/ai_style_077.c \
	src/npc/ai_style_078.c \
	src/npc/ai_style_079.c \
	src/npc/ai_style_080.c \
	src/npc/ai_style_081.c \
	src/npc/ai_style_082.c \
	src/npc/ai_style_083.c \
	src/npc/ai_style_084.c \
	src/npc/ai_style_086.c \
	src/npc/ai_style_087.c \
	src/npc/ai_style_088.c \
	src/npc/ai_style_090.c \
	src/npc/ai_style_085.c src/npc/ai_style_089.c src/npc/ai_style_091.c src/npc/ai_style_092.c \
	src/npc/ai_style_093.c \
	src/npc/ai_style_094.c \
	src/npc/ai_style_097.c \
	src/npc/ai_style_095.c src/npc/ai_style_096.c src/npc/ai_style_099.c src/npc/ai_style_100.c src/npc/ai_style_101.c \
	src/npc/ai_style_102.c \
	src/npc/ai_style_105.c \
	src/npc/ai_style_106.c \
	src/npc/ai_style_103.c src/npc/ai_style_104.c src/npc/ai_style_107.c \
	src/npc/ai_style_108.c src/npc/ai_style_109.c src/npc/ai_style_110.c src/npc/ai_style_111.c \
	src/npc/ai_style_112.c src/npc/ai_style_113.c \
	src/npc/ai_style_114.c src/npc/ai_style_115.c src/npc/ai_style_116.c \
	src/npc/ai_style_117.c \
	src/npc/ai_style_118.c src/npc/ai_style_119.c \
	src/npc/ai_style_120.c \
src/npc/ai_style_121.c src/npc/ai_style_122.c src/npc/ai_style_123.c src/npc/ai_style_125.c \
	src/npc/npc_collision.c src/npc/npc_new.c src/npc/npc_slots.c src/npc/spawn_npc.c \
	src/npc/npc_spawn_tables.c \
	src/npc/combat.c src/npc/hit_effect_more.c src/npc/loot.c \
	src/npc/spawn_boss.c \
	src/npc/moon_lord_countdown.c \
	src/npc/death_events.c \
	src/npc/despawn.c
PROJ_TICK_SRCS := src/projectile/projectile_update.c src/projectile/explosion.c src/projectile/projectile_tiles.c src/projectile/projectile_switch_tiles.c src/projectile/ai_style_000.c \
	src/projectile/ai_style_010.c \
	src/projectile/ai_style_109.c src/projectile/ai_style_110.c src/projectile/ai_style_127.c \
	src/projectile/ai_style_001.c src/projectile/ai_style_002.c \
	src/projectile/ai_style_003.c src/projectile/ai_style_004.c \
	src/projectile/ai_style_005.c src/projectile/ai_style_006.c \
	src/projectile/ai_style_007.c \
	src/projectile/ai_style_008.c src/projectile/ai_style_009.c \
	src/projectile/ai_style_011.c \
	src/projectile/ai_style_012.c src/projectile/ai_style_013.c \
	src/projectile/ai_style_014.c src/projectile/ai_style_015.c \
	src/projectile/ai_style_016.c src/projectile/ai_style_017.c \
	src/projectile/ai_style_018.c src/projectile/ai_style_019.c \
	src/projectile/ai_style_020.c \
	src/projectile/ai_style_021.c \
	src/projectile/ai_style_022.c src/projectile/ai_style_023.c \
	src/projectile/ai_style_024.c \
	src/projectile/ai_style_025.c src/projectile/ai_style_026.c \
	src/projectile/ai_style_027.c \
	src/projectile/ai_style_028.c \
	src/projectile/ai_style_029.c \
	src/projectile/ai_style_030.c \
	src/projectile/ai_style_031.c \
	src/projectile/ai_style_032.c \
	src/projectile/ai_style_033.c \
	src/projectile/ai_style_034.c \
	src/projectile/ai_style_035.c \
	src/projectile/ai_style_036.c \
	src/projectile/ai_style_037.c \
	src/projectile/ai_style_038.c \
	src/projectile/ai_style_039.c \
	src/projectile/ai_style_140.c \
	src/projectile/ai_style_142.c \
	src/projectile/portal.c \
	src/projectile/draw_writes.c \
	src/projectile/ai_style_123.c \
	src/projectile/ai_style_126.c \
	src/projectile/ai_style_040.c \
	src/projectile/ai_style_041.c \
	src/projectile/ai_style_042.c \
	src/projectile/ai_style_043.c \
	src/projectile/ai_style_044.c \
	src/projectile/ai_style_045.c \
	src/projectile/ai_style_046.c \
	src/projectile/ai_style_048.c \
	src/projectile/ai_style_049.c \
	src/projectile/ai_style_050.c \
	src/projectile/ai_style_051.c \
	src/projectile/ai_style_052.c \
	src/projectile/ai_style_053.c \
	src/projectile/ai_style_054.c \
	src/projectile/ai_style_055.c src/projectile/ai_style_056.c src/projectile/ai_style_194.c \
	src/projectile/ai_style_057.c \
	src/projectile/ai_style_058.c \
	src/projectile/ai_style_059.c \
	src/projectile/ai_style_060.c \
	src/projectile/ai_style_115.c \
	src/projectile/ai_style_116.c \
	src/projectile/ai_style_061.c \
	src/projectile/ai_style_062.c \
	src/projectile/ai_style_063.c \
	src/projectile/ai_style_064.c \
	src/projectile/ai_style_065.c \
	src/projectile/ai_style_067.c \
	src/projectile/ai_style_068.c \
	src/projectile/ai_style_069.c \
	src/projectile/ai_style_070.c \
	src/projectile/ai_style_071.c \
	src/projectile/ai_style_072.c \
	src/projectile/ai_style_073.c \
	src/projectile/ai_style_074.c \
	src/projectile/ai_style_075.c \
	src/projectile/ai_style_076.c \
	src/projectile/ai_style_077.c \
	src/projectile/ai_style_078.c \
	src/projectile/ai_style_079.c \
	src/projectile/ai_style_080.c \
	src/projectile/ai_style_084.c \
	src/projectile/ai_style_086.c \
	src/projectile/ai_style_087.c \
	src/projectile/ai_style_089.c \
	src/projectile/ai_style_091.c \
	src/projectile/ai_style_092.c \
	src/projectile/ai_style_093.c src/projectile/ai_style_094.c src/projectile/ai_style_095.c \
	src/projectile/ai_style_096.c \
	src/projectile/ai_style_099.c \
	src/projectile/ai_style_100.c \
	src/projectile/ai_style_111.c \
	src/projectile/ai_style_113.c \
	src/projectile/ai_style_117.c \
	src/projectile/ai_style_120.c \
	src/projectile/ai_style_121.c \
	src/projectile/ai_style_124.c \
	src/projectile/ai_style_125.c \
	src/projectile/ai_style_150.c \
	src/projectile/ai_style_090.c \
	src/projectile/ai_style_089.c \
	src/projectile/ai_style_101.c \
	src/projectile/ai_style_047.c \
	src/projectile/ai_style_129.c \
	src/projectile/ai_style_130.c \
	src/projectile/ai_style_131.c src/projectile/ai_style_132.c src/projectile/ai_style_133.c src/projectile/ai_style_134.c src/projectile/ai_style_135.c src/projectile/ai_style_136.c src/projectile/ai_style_137.c src/projectile/ai_style_139.c \
	src/projectile/ai_style_156.c \
	src/projectile/ai_style_158.c \
	src/projectile/ai_style_159.c \
	src/projectile/ai_style_160.c \
	src/projectile/ai_style_149.c \
	src/projectile/ai_style_144.c \
	src/projectile/ai_style_145.c \
	src/projectile/ai_style_155.c \
	src/projectile/ai_style_161.c \
	src/projectile/ai_style_138.c \
	src/projectile/ai_style_157.c \
	src/projectile/ai_style_162.c \
	src/projectile/ai_style_163.c \
	src/projectile/ai_style_147.c \
	src/projectile/ai_style_148.c \
	src/projectile/ai_style_153.c \
	src/projectile/ai_style_164.c \
	src/projectile/ai_style_165.c \
	src/projectile/ai_style_168.c \
	src/projectile/ai_style_174.c \
	src/projectile/ai_style_182.c \
	src/projectile/ai_style_183.c \
	src/projectile/ai_style_187.c \
	src/projectile/ai_style_189.c \
	src/projectile/ai_style_190.c \
	src/projectile/ai_style_191.c \
	src/projectile/ai_style_194.c \
	src/projectile/ai_style_151.c \
	src/projectile/ai_style_152.c \
	src/projectile/ai_style_154.c \
	src/projectile/ai_style_167.c \
	src/projectile/ai_style_175.c \
	src/projectile/ai_style_178.c \
	src/projectile/ai_style_179.c \
	src/projectile/ai_style_180.c \
	src/projectile/ai_style_166.c \
	src/projectile/ai_style_176.c \
	src/projectile/ai_style_181.c \
	src/projectile/ai_style_185.c \
	src/projectile/ai_style_186.c \
	src/projectile/ai_style_177.c \
	src/projectile/ai_style_184.c \
	src/projectile/ai_style_169.c \
	src/projectile/ai_style_172.c \
	src/projectile/ai_style_173.c \
	src/projectile/ai_style_188.c \
	src/projectile/ai_style_192.c \
	src/projectile/ai_style_171.c \
	src/projectile/ai_style_193.c \
	src/projectile/ai_style_195.c \
	src/projectile/ai_style_170.c \
	src/projectile/ai_style_066.c \
	src/projectile/ai_style_088.c src/projectile/ai_style_098.c src/projectile/ai_style_107.c src/projectile/ai_style_103.c src/projectile/ai_style_122.c src/projectile/ai_style_082.c src/projectile/ai_style_081.c src/projectile/ai_style_097.c src/projectile/ai_style_118.c \
	src/projectile/ai_style_102.c \
	src/projectile/ai_style_104.c \
	src/projectile/ai_style_105.c \
	src/projectile/ai_style_106.c \
	src/projectile/ai_style_108.c \
	src/projectile/ai_style_112.c \
	src/projectile/projectile_new.c src/projectile/projectile_shell.c
TICK_ITEM_SUPPORT := src/collision/collision_tile.c src/collision/tile_collision.c \
	src/worldgen/tile_query.c \
	src/tables/item_defaults.c src/tables/item_sets.c src/tables/recipes.c src/tables/texture_sizes.c src/tables/tile_object_data.c \
	src/sim/player_helper.c
TICK_WORLD_SUPPORT := src/collision/collision_query.c src/tables/wall_sets.c
TICK_SHARED_SUPPORT := src/numeric/numeric.c src/tables/npc_sets.c src/tables/tile_sets.c src/tables/gore_sizes.c \
	src/tables/npc_defaults.c src/tables/projectile_defaults.c src/tables/npc_drops.c
TICK_SRCS := $(TICK_CODEC_SRCS) $(TICK_DRIVER_SRCS)
TICK_INC := -Isrc/tick -Isrc/collision -Isrc/world
# Lane asan recipes compile generated table bit helpers in one cc command.
SAN_CFLAGS += -Wno-error=sign-conversion -Wno-sign-conversion
TICK_CHECKPOINT_TEST := $(OUT)/tick_checkpoint_test
TICK_CHECKPOINT_REWRITE := $(OUT)/tick_checkpoint_rewrite
TICK_CHECKPOINT_REWRITE_ASAN := $(OUT)/tick_checkpoint_rewrite.asan
TICK_DRIVER_TEST := $(OUT)/tick_driver_test
TICK_DRIVER_TEST_ASAN := $(OUT)/tick_driver_test.asan
TICK_SIM_TEST := $(OUT)/tick_sim_test
TICK_SIM_TEST_ASAN := $(OUT)/tick_sim_test.asan
TICK_ACCEPT := $(OUT)/tick_accept
TICK_ACCEPT_ASAN := $(OUT)/tick_accept.asan
TICK_TAPE := $(OUT)/tick_tape
TICK_TAPE_ASAN := $(OUT)/tick_tape.asan
TICK_REWRITE_OUT := $(OUT)/tick-rewrite
UV_PYTHON ?= uv run --no-project python

TICK_BASE_SRCS := src/checkpoint/checkpoint.c src/world/world.c \
	src/unified_random/unified_random.c src/random/random.c
TICK_LINK_SRCS := $(TICK_CODEC_SRCS) $(TICK_BASE_SRCS)
TICK_DRIVER_STAMP := $(OUT)/obj-tick/.driver
TICK_DRIVER_SAN_STAMP := $(OUT)/obj-tick-asan/.driver
TICK_DRIVER_LINK := $(TICK_SRCS) $(TICK_BASE_SRCS) src/rng/rng_stream.c \
	$(NPC_TICK_SRCS) $(PROJ_TICK_SRCS) $(TICK_ITEM_SUPPORT) $(TICK_WORLD_SUPPORT) $(TICK_SHARED_SUPPORT) \
	src/tables/proj_sets.c $(TICK_TILE_CORE_SRCS)
# 252 lane rules list $(NPC_TICK_SRCS) as prerequisites next to
# $(TICK_DRIVER_STAMP), which already follows every one of those objects.
# The source prerequisite relinked ~130 npc tests on any edit or touch of an
# npc .c, even one that compiles to the same bytes. TICK_DRIVER_LINK holds
# the list from here on; the name is empty for the lane .mk files below.
NPC_TICK_SRCS :=
-include tick/player-movement.mk
-include tick/player-update-full.mk
-include tick/player.mk
-include tick/player-buffs.mk
-include tick/player-update-immunity.mk
-include tick/player-reset-effects.mk
-include tick/player-update-jump-height.mk
-include tick/player-npc-collision.mk
-include tick/player-hurt-modifiers.mk
-include tick/player-hurt-residues.mk
-include tick/player-grapple.mk
-include tick/player-item-swing.mk
-include tick/player-buckets-cut-tiles.mk
-include tick/player-melee-hit-effects.mk
-include tick/player-melee-hit-residues.mk
-include tick/player-life-regen.mk
-include tick/player-touching-tiles.mk
-include tick/player-add-buff-arms.mk
-include tick/player-update-biomes.mk
-include tick/player-update-equips.mk
-include tick/player-update-dyes.mk
-include tick/player-item-consume.mk
-include tick/player-item-consume-residues.mk
-include tick/player-item-shoot.mk
-include tick/player-item-shoot-residues.mk
-include tick/player-item-check-residues.mk
-include tick/player-item-place.mk
-include tick/player-item-place-residues.mk
-include tick/player-wings.mk
-include tick/player-mounts.mk
-include tick/player-mount-residues.mk
-include tick/player-minion-target.mk
-include tick/player-debuffs.mk
-include tick/npc-buffs.mk
-include tick/npc-buff-dots.mk
-include tick/npc-buff-residues.mk
-include tick/npc-water-collision.mk
-include tick/player-lava-honey.mk
-include tick/player-lava-honey-residues.mk
-include tick/player-fall-damage.mk
-include tick/player-water-breath.mk
-include tick/player-quick-actions.mk
-include tick/player-quick-actions-residues.mk
-include tick/player-crafting.mk
-include tick/item-find-recipes-contexts.mk
-include tick/player-fishing-catch.mk
-include tick/player-fishing-residues.mk
-include tick/player-mana-regen.mk
-include tick/player-death-respawn.mk
-include tick/player-item-drop.mk
-include tick/player-rope-climb.mk
-include tick/player-chest-open.mk
-include tick/player-recall-mirror.mk
-include tick/player-teleport-visuals.mk
-include tick/player-bed-spawn.mk
-include tick/player-permanent-upgrades.mk
-include tick/player-bug-net.mk
-include tick/player-dash.mk
-include tick/player-dash-residues.mk
-include tick/player-extra-jumps.mk
-include tick/player-accessory-prefix-benefits.mk
-include tick/player-update-equips-residues.mk
-include tick/npc-style0.mk
-include tick/npc-style1.mk
-include tick/npc-style2.mk
-include tick/npc-style3.mk
-include tick/npc-style4.mk
-include tick/npc-style5.mk
-include tick/npc-style6.mk
-include tick/npc-style7.mk
-include tick/npc-town-attack.mk
-include tick/npc-town-attack-residues.mk
-include tick/npc-find-frame-styles.mk
-include tick/npc-style8.mk
-include tick/npc-style9.mk
-include tick/npc-style10.mk
-include tick/npc-style11.mk
-include tick/npc-style12.mk
-include tick/npc-style13.mk
-include tick/npc-style14.mk
-include tick/npc-style15.mk
-include tick/npc-style16.mk
-include tick/npc-style17.mk
-include tick/npc-style18.mk
-include tick/npc-style19.mk
-include tick/npc-style20.mk
-include tick/npc-style21.mk
-include tick/npc-style22.mk
-include tick/npc-style23.mk
-include tick/npc-style24.mk
-include tick/npc-style25.mk
-include tick/npc-style26.mk
-include tick/npc-style27.mk
-include tick/npc-style28.mk
-include tick/npc-style29.mk
-include tick/npc-style30.mk
-include tick/npc-style31.mk
-include tick/npc-style32.mk
-include tick/npc-style33.mk
-include tick/npc-style34.mk
-include tick/npc-style35.mk
-include tick/npc-style36.mk
-include tick/npc-style37.mk
-include tick/npc-style38.mk
-include tick/npc-style39.mk
-include tick/npc-style40.mk
-include tick/npc-style41.mk
-include tick/npc-style42.mk
-include tick/npc-style43.mk
-include tick/npc-style44.mk
-include tick/npc-style45.mk
-include tick/npc-style46.mk
-include tick/npc-style47.mk
-include tick/npc-style48.mk
-include tick/npc-style49.mk
-include tick/npc-style50.mk
-include tick/npc-style51.mk
-include tick/npc-style52.mk
-include tick/npc-style53.mk
-include tick/npc-style54.mk
-include tick/npc-style55.mk
-include tick/npc-style56.mk
-include tick/npc-style57.mk
-include tick/npc-style58.mk
-include tick/npc-style59.mk
-include tick/npc-style60.mk
-include tick/npc-style61.mk
-include tick/npc-style62.mk
-include tick/npc-style63.mk
-include tick/npc-style64.mk
-include tick/npc-style65.mk
-include tick/npc-style66.mk
-include tick/npc-style67.mk
-include tick/npc-style68.mk
-include tick/npc-style69.mk
-include tick/npc-style69-duke-enrage.mk
-include tick/npc-style70.mk
-include tick/npc-style71.mk
-include tick/npc-style72.mk
-include tick/npc-style73.mk
-include tick/npc-style74.mk
-include tick/npc-style75.mk
-include tick/npc-style76.mk
-include tick/npc-style77.mk
-include tick/npc-style78.mk
-include tick/npc-style79.mk
-include tick/npc-style80.mk
-include tick/npc-style81.mk
-include tick/npc-style82.mk
-include tick/npc-style83.mk
-include tick/npc-style84.mk
-include tick/npc-style85.mk
-include tick/npc-style86.mk
-include tick/npc-style87.mk
-include tick/npc-style88.mk
-include tick/npc-style89.mk
-include tick/npc-style90.mk
-include tick/npc-style91.mk
-include tick/npc-style92.mk
-include tick/npc-style93.mk
-include tick/npc-style94.mk
-include tick/npc-style95.mk
-include tick/npc-style96.mk
-include tick/npc-style97.mk
-include tick/npc-style99.mk
-include tick/npc-style100.mk
-include tick/npc-style101.mk
-include tick/npc-style102.mk
-include tick/npc-style103.mk
-include tick/npc-style104.mk
-include tick/npc-style105.mk
-include tick/npc-style106.mk
-include tick/npc-style107.mk
-include tick/npc-style108.mk
-include tick/npc-style109.mk
-include tick/npc-style110.mk
-include tick/npc-style111.mk
-include tick/npc-style112.mk
-include tick/npc-style113.mk
-include tick/npc-style114.mk
-include tick/npc-style115.mk
-include tick/npc-style116.mk
-include tick/npc-style117.mk
-include tick/npc-style118.mk
-include tick/npc-style119.mk
-include tick/npc-style120.mk
-include tick/npc-style121.mk
-include tick/npc-style122.mk
-include tick/npc-style123.mk
-include tick/npc-style125.mk
-include tick/npc-find-frame.mk

-include tick/item-update.mk
-include tick/item-prefix.mk
-include tick/item-monster-pickup-despawn.mk
-include tick/npc-death-loot.mk
-include tick/npc-death-events.mk
-include tick/npc-drop-money-banners.mk
-include tick/npc-loot-drop-rules.mk
-include tick/npc-death-loot-residues.mk
-include tick/npc-death-events-residues.mk
-include tick/item-pickup.mk
-include tick/item-pickup-specials.mk
-include tick/item-new-item.mk
-include tick/item-update-liquids.mk
-include tick/world-update.mk
-include tick/world-time-transitions.mk
-include tick/world-weather-lightning.mk
-include tick/world-invasion-active.mk
-include tick/world-invasion-start.mk
-include tick/world-hardmode-spread.mk
-include tick/world-hardmode-start.mk
-include tick/world-liquid-flow.mk
-include tick/world-tile-growth.mk
-include tick/world-tile-frame.mk
-include tick/world-tile-fall.mk
-include tick/world-wiring-mech.mk
-include tick/world-meteor-drop.mk
-include tick/world-pressure-plates.mk
-include tick/projectile-update.mk
-include tick/projectile-shell.mk
-include tick/projectile-tile-collide.mk
-include tick/projectile-kill-tiles.mk
-include tick/projectile-switch-tiles.mk
-include tick/proj-style0.mk
-include tick/proj-style1.mk
-include tick/proj-style2.mk
-include tick/proj-style3.mk
-include tick/proj-style4.mk
-include tick/proj-style5.mk
-include tick/proj-style6.mk
-include tick/proj-style7.mk
-include tick/proj-style8.mk
-include tick/proj-style9.mk
-include tick/proj-style10.mk
-include tick/proj-style11.mk
-include tick/proj-style12.mk
-include tick/proj-style13.mk
-include tick/proj-style14.mk
-include tick/proj-style15.mk
-include tick/proj-style16.mk
-include tick/proj-style17.mk
-include tick/proj-style18.mk
-include tick/proj-style19.mk
-include tick/proj-style20.mk
-include tick/proj-style21.mk
-include tick/proj-style22.mk
-include tick/proj-style23.mk
-include tick/proj-style24.mk
-include tick/proj-style25.mk
-include tick/proj-style26.mk
-include tick/proj-style27.mk
-include tick/proj-style28.mk
-include tick/proj-style29.mk
-include tick/proj-style30.mk
-include tick/proj-style31.mk
-include tick/proj-style32.mk
-include tick/proj-style33.mk
-include tick/proj-style34.mk
-include tick/proj-style35.mk
-include tick/proj-style36.mk
-include tick/proj-style40.mk
-include tick/proj-style41.mk
-include tick/proj-style42.mk
-include tick/proj-style43.mk
-include tick/proj-style44.mk
-include tick/proj-style45.mk
-include tick/proj-style46.mk
-include tick/proj-style48.mk
-include tick/proj-style49.mk
-include tick/proj-style50.mk
-include tick/proj-style51.mk
-include tick/proj-style52.mk
-include tick/proj-style53.mk
-include tick/proj-style54.mk
-include tick/proj-style55.mk
-include tick/proj-style57.mk
-include tick/proj-style58.mk
-include tick/proj-style59.mk
-include tick/projectile-fishing-bobber.mk
-include tick/proj-style62.mk
-include tick/proj-style63.mk
-include tick/proj-style64.mk
-include tick/proj-style65.mk
-include tick/proj-style67.mk
-include tick/proj-style68.mk
-include tick/proj-style70.mk
-include tick/proj-style71.mk
-include tick/proj-style72.mk
-include tick/proj-style73-92-117-144.mk
-include tick/proj-style75.mk
-include tick/proj-style75-residues.mk
-include tick/proj-style76.mk
-include tick/proj-style77.mk
-include tick/proj-style78.mk
-include tick/proj-style80.mk
-include tick/proj-style84.mk
-include tick/proj-style86.mk
-include tick/proj-style87.mk
-include tick/proj-style91.mk
-include tick/proj-style93.mk
-include tick/proj-style95.mk
-include tick/proj-style96.mk
-include tick/proj-style99.mk
-include tick/proj-style100.mk
-include tick/proj-style111.mk
-include tick/proj-style113.mk
-include tick/proj-style120.mk
-include tick/proj-style121.mk
-include tick/proj-style124.mk
-include tick/proj-style130.mk
-include tick/proj-style131.mk
-include tick/proj-style134.mk
-include tick/proj-style137.mk
-include tick/proj-style139.mk
-include tick/proj-style156.mk
-include tick/proj-style158.mk
-include tick/proj-style159.mk
-include tick/proj-style160.mk
-include tick/proj-style149.mk
-include tick/proj-style145.mk
-include tick/proj-style155.mk
-include tick/proj-style161.mk
-include tick/proj-style138.mk
-include tick/proj-style157.mk
-include tick/proj-style162.mk
-include tick/proj-style163.mk
-include tick/proj-style147.mk
-include tick/proj-style148.mk
-include tick/proj-style153.mk
-include tick/proj-style164.mk
-include tick/proj-style165.mk
-include tick/proj-style168.mk
-include tick/proj-style174.mk
-include tick/proj-style182.mk
-include tick/proj-style183.mk
-include tick/proj-style187.mk
-include tick/proj-style189.mk
-include tick/proj-style190.mk
-include tick/proj-style191.mk
-include tick/proj-style194.mk
-include tick/proj-style152.mk
-include tick/proj-style154.mk
-include tick/proj-style167.mk
-include tick/proj-style175.mk
-include tick/proj-style178.mk
-include tick/proj-style179.mk
-include tick/proj-style180.mk
-include tick/proj-style166.mk
-include tick/proj-style176.mk
-include tick/proj-style181.mk
-include tick/proj-style185.mk
-include tick/proj-style186.mk
-include tick/proj-style177.mk
-include tick/proj-style184.mk
-include tick/proj-style169.mk
-include tick/proj-style172.mk
-include tick/proj-style173.mk
-include tick/proj-style188.mk
-include tick/proj-style192.mk
-include tick/proj-style171.mk
-include tick/proj-style193.mk
-include tick/proj-style195.mk
-include tick/proj-style170.mk
-include tick/proj-style66-88-102-106-108-112.mk
-include tick/tape-e0.mk
-include tick/tape-e0-dense.mk
-include tick/tape-e1.mk
-include tick/tape-e2.mk
-include tick/tape-e3.mk
-include tick/npc-spawn.mk
-include tick/npc-combat-strike.mk
-include tick/npc-slot-reuse.mk
-include tick/npc-despawn.mk
-include tick/world-time-events.mk
-include tick/npc-spawn-underground.mk
-include tick/player-item-tools.mk
-include tick/world-kill-tile-drops.mk
-include tick/world-town-npc-spawn.mk
-include tick/npc-spawn-boss.mk
-include tick/world-sandstorm.mk
-include tick/item-coins-inventory.mk
-include tick/projectile-explosion-tiles.mk
-include tick/projectile-hostile-hit.mk
-include tick/projectile-hostile-hit-residues.mk
-include tick/world-doors.mk
-include tick/world-housing-check.mk
-include tick/world-orb-smash.mk
-include tick/npc-strike-modifiers.mk
-include tick/npc-update-residues.mk
-include tick/npc-frame-trail-residues.mk
-include tick/world-boss-night-spawn.mk
-include tick/world-pylon-moonlord.mk
-include tick/npc-spawn-on-player-bosses.mk
-include tick/npc-combat-strike-residues.mk
-include tick/projectile-kill-update-residues.mk
-include tick/npc-combat-hit-residues.mk

# player-movement.mk appends numeric.c; keep one copy of each source.
TICK_DRIVER_LINK := $(sort $(TICK_DRIVER_LINK))

# Compile the tick driver sources once, as objects (ccache, -MMD header deps),
# instead of inside every tick test binary's cc call (that recompiled ~400
# sources per binary: 40 s and 37 CPU-seconds each, 8.9 CPU-hours for a clean
# test-build). Test recipes link $(TICK_DRIVER_OBJS) (every object, like the
# old all-sources compile); prerequisite lines use the stamp, because they are
# expanded when each lane .mk is read, before this list is final.
TICK_DRIVER_OBJ_DIR := $(OUT)/obj-tick
TICK_DRIVER_SAN_OBJ_DIR := $(OUT)/obj-tick-asan
TICK_DRIVER_OBJS := $(patsubst %.c,$(TICK_DRIVER_OBJ_DIR)/%.o,$(TICK_DRIVER_LINK))
TICK_DRIVER_SAN_OBJS := $(patsubst %.c,$(TICK_DRIVER_SAN_OBJ_DIR)/%.o,$(TICK_DRIVER_LINK))

$(TICK_DRIVER_OBJ_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(CFLAGS) $(TICK_INC) -MMD -MP -c $< -o $@

$(TICK_DRIVER_SAN_OBJ_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(SAN_CFLAGS) $(TICK_INC) -MMD -MP -c $< -o $@

# The stamp holds a hash of the objects and is rewritten only when it
# changes: a touched source or header that compiles to the same bytes (a
# ccache hit, a comment edit, a sync that resets mtimes) leaves the ~310
# tick test binaries alone instead of relinking every one.
$(TICK_DRIVER_STAMP): $(TICK_DRIVER_OBJS)
	@mkdir -p $(dir $@)
	@sum=$$(cat $(TICK_DRIVER_OBJS) | md5sum); \
		test -r $@ && test "$$(cat $@)" = "$$sum" || printf '%s\n' "$$sum" > $@

$(TICK_DRIVER_SAN_STAMP): $(TICK_DRIVER_SAN_OBJS)
	@mkdir -p $(dir $@)
	@touch $@

# Town NPC name lists (NPC.getNewNPCName) from tModLoader's en-US Town.json,
# generated into $(OUT)/gen at build time so the game text stays out of git.
# The build fails closed when the file is missing (the SPEC.md bootstrap
# appendix regenerates the tML tree). Hosts without the tML tree pass a copy
# kept outside git: make TOWN_NAMES_JSON=/path/to/Town.json.
TOWN_NAMES_JSON ?= $(LUMINITE_ROOT)/cs/tModLoader/src/tModLoader/Terraria/Localization/Content/en-US/Town.json
TOWN_NAMES_INC := $(OUT)/gen/town_npc_names.inc

$(TOWN_NAMES_INC): tools/gen_town_npc_names.sh
	@test -r $(TOWN_NAMES_JSON) || { echo "missing $(TOWN_NAMES_JSON): the town NPC name table needs tModLoader's en-US Town.json (TOWN_NAMES_JSON=...)" >&2; exit 1; }
	@mkdir -p $(dir $@)
	sh tools/gen_town_npc_names.sh $(TOWN_NAMES_JSON) > $@.tmp
	@mv $@.tmp $@

$(TICK_DRIVER_OBJ_DIR)/src/npc/npc_new.o $(TICK_DRIVER_SAN_OBJ_DIR)/src/npc/npc_new.o: $(TOWN_NAMES_INC)
# TICK_INC, not CFLAGS: run-sweep passes CFLAGS on the command line.
$(TICK_DRIVER_OBJ_DIR)/src/npc/npc_new.o $(TICK_DRIVER_SAN_OBJ_DIR)/src/npc/npc_new.o: TICK_INC += -I$(OUT)/gen

-include $(TICK_DRIVER_OBJS:.o=.d) $(TICK_DRIVER_SAN_OBJS:.o=.d)

.PHONY: tick-schema tick-schema-check tick-sim-inc tick-sim-inc-check \
	tick-rewrite-check tick-accept-fast tick-accept-inspect tick-tape-fast

tick-schema:
	@mkdir -p $(OUT)/tick-schema-a $(OUT)/tick-schema-b
	$(UV_PYTHON) $(TICK_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-schema-a $(TICK_PACKED)
	$(UV_PYTHON) $(TICK_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-schema-b $(TICK_PACKED)
	@for f in tick_schema_header.inc tick_schema_fields.inc tick_schema_layouts.inc; do \
		cmp -s $(OUT)/tick-schema-a/$$f $(OUT)/tick-schema-b/$$f || { echo "FAIL tick-schema $$f not byte-identical"; exit 1; }; \
		cp $(OUT)/tick-schema-a/$$f src/tick/$$f; \
	done
	$(UV_PYTHON) $(TICK_GEN) selftest $(TICK_SCHEMA_JSON) $(TICK_PACKED)
	@echo "PASS tick-schema byte-identical regenerate"

tick-schema-check:
	@mkdir -p $(OUT)/tick-schema-check-a $(OUT)/tick-schema-check-b
	$(UV_PYTHON) $(TICK_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-schema-check-a $(TICK_PACKED)
	$(UV_PYTHON) $(TICK_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-schema-check-b $(TICK_PACKED)
	@for f in tick_schema_header.inc tick_schema_fields.inc tick_schema_layouts.inc; do \
		cmp -s $(OUT)/tick-schema-check-a/$$f $(OUT)/tick-schema-check-b/$$f || { echo "FAIL tick-schema-check $$f not byte-identical"; exit 1; }; \
		cmp -s $(OUT)/tick-schema-check-a/$$f src/tick/$$f || { echo "FAIL tick-schema-check stale src/tick/$$f; run make tick-schema"; exit 1; }; \
	done
	$(UV_PYTHON) $(TICK_GEN) selftest $(TICK_SCHEMA_JSON) $(TICK_PACKED)
	@echo "PASS tick-schema-check generated files current"

tick-sim-inc:
	@mkdir -p $(OUT)/tick-sim-inc-a $(OUT)/tick-sim-inc-b
	$(UV_PYTHON) $(TICK_SIM_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-sim-inc-a $(TICK_PACKED)
	$(UV_PYTHON) $(TICK_SIM_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-sim-inc-b $(TICK_PACKED)
	@for f in tick_sim_layout.inc tick_sim_bind.inc; do \
		cmp -s $(OUT)/tick-sim-inc-a/$$f $(OUT)/tick-sim-inc-b/$$f || { echo "FAIL tick-sim-inc $$f not byte-identical"; exit 1; }; \
		cp $(OUT)/tick-sim-inc-a/$$f src/tick/$$f; \
	done
	$(UV_PYTHON) $(TICK_SIM_GEN) selftest $(TICK_SCHEMA_JSON) $(TICK_PACKED)
	@echo "PASS tick-sim-inc byte-identical regenerate"

tick-sim-inc-check:
	@mkdir -p $(OUT)/tick-sim-inc-check-a $(OUT)/tick-sim-inc-check-b
	$(UV_PYTHON) $(TICK_SIM_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-sim-inc-check-a $(TICK_PACKED)
	$(UV_PYTHON) $(TICK_SIM_GEN) $(TICK_SCHEMA_JSON) $(OUT)/tick-sim-inc-check-b $(TICK_PACKED)
	@for f in tick_sim_layout.inc tick_sim_bind.inc; do \
		cmp -s $(OUT)/tick-sim-inc-check-a/$$f $(OUT)/tick-sim-inc-check-b/$$f || { echo "FAIL tick-sim-inc-check $$f not byte-identical"; exit 1; }; \
		cmp -s $(OUT)/tick-sim-inc-check-a/$$f src/tick/$$f || { echo "FAIL tick-sim-inc-check stale src/tick/$$f; run make tick-sim-inc"; exit 1; }; \
	done
	$(UV_PYTHON) $(TICK_SIM_GEN) selftest $(TICK_SCHEMA_JSON) $(TICK_PACKED)
	@echo "PASS tick-sim-inc-check generated files current"

$(TICK_CHECKPOINT_TEST): tests/tick_checkpoint_test.c $(TICK_LINK_SRCS) \
		include/terraria/tick_checkpoint.h $(TICK_SCHEMA_INC) \
		src/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/tick_checkpoint_test.c $(TICK_LINK_SRCS) $(LDLIBS)

$(TICK_CHECKPOINT_REWRITE): tests/tick_checkpoint_rewrite.c $(TICK_LINK_SRCS) \
		include/terraria/tick_checkpoint.h $(TICK_SCHEMA_INC) \
		src/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/tick_checkpoint_rewrite.c $(TICK_LINK_SRCS) $(LDLIBS)

$(TICK_CHECKPOINT_REWRITE_ASAN): tests/tick_checkpoint_rewrite.c $(TICK_LINK_SRCS) \
		include/terraria/tick_checkpoint.h $(TICK_SCHEMA_INC) \
		src/checkpoint/section_fields.inc
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ tests/tick_checkpoint_rewrite.c $(TICK_LINK_SRCS) $(LDLIBS)

$(TICK_DRIVER_TEST): tests/tick_driver_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/tick_driver_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(TICK_SIM_TEST): tests/tick_sim_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/tick_sim_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(TICK_SIM_TEST_ASAN): tests/tick_sim_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ tests/tick_sim_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

$(TICK_DRIVER_TEST_ASAN): tests/tick_driver_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ tests/tick_driver_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

$(TICK_ACCEPT): tests/tick_accept.c $(TICK_DRIVER_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/tick_accept.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(TICK_ACCEPT_ASAN): tests/tick_accept.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ tests/tick_accept.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

# tick_tape.c compiles to its own object (ccache, -MMD), so an edit to one
# port source relinks tick_tape without recompiling this 3,400-line file
# (about 1 s of every lane.sh check rebuild).
TICK_TAPE_OBJ := $(TICK_DRIVER_OBJ_DIR)/tests/tick_tape.o
$(TICK_TAPE_OBJ): tests/tick_tape.c $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(CFLAGS) $(TICK_INC) -MMD -MP -c $< -o $@
-include $(TICK_TAPE_OBJ:.o=.d)

$(TICK_TAPE): $(TICK_TAPE_OBJ) $(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(TICK_TAPE_OBJ) $(TICK_DRIVER_OBJS) $(LDLIBS)

# Batched RL environment over the tick (stardust/train drives it).
TICK_ENV := $(OUT)/tick_env
$(TICK_ENV): tests/tick_env.c $(TICK_DRIVER_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/tick_env.c $(TICK_DRIVER_OBJS) $(LDLIBS)
.PHONY: tick-env
tick-env: $(TICK_ENV)

# tick_env worlds stepped by threads in one process: parity gate against
# serial and forked stepping, throughput, memory and reset paths.
TICK_MT_BENCH := $(OUT)/tick_mt_bench
$(TICK_MT_BENCH): tests/tick_mt_bench.c tests/tick_env.c $(TICK_DRIVER_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -Itests -o $@ tests/tick_mt_bench.c $(TICK_DRIVER_OBJS) $(LDLIBS) -lpthread
.PHONY: tick-mt-bench
tick-mt-bench: $(TICK_MT_BENCH)

# libhellstone_env.so: tick_env worlds stepped in-process by a persistent
# thread pool (include/terraria/mt_env.h, src/tick/mt_env.c). The tick
# objects are compiled a second time with -fPIC for the shared library;
# hidden visibility and no semantic interposition keep internal calls direct
# (inlinable, no PLT) and TLS on the local-dynamic model, as in tick_env.
MT_PIC_FLAGS := -fPIC -fvisibility=hidden -fno-semantic-interposition
TICK_DRIVER_PIC_OBJ_DIR := $(OUT)/obj-tick-pic
TICK_DRIVER_PIC_OBJS := $(patsubst %.c,$(TICK_DRIVER_PIC_OBJ_DIR)/%.o,$(TICK_DRIVER_LINK))
$(TICK_DRIVER_PIC_OBJ_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(CFLAGS) $(MT_PIC_FLAGS) $(TICK_INC) -MMD -MP -c $< -o $@
$(TICK_DRIVER_PIC_OBJ_DIR)/src/npc/npc_new.o: $(TOWN_NAMES_INC)
$(TICK_DRIVER_PIC_OBJ_DIR)/src/npc/npc_new.o: TICK_INC += -I$(OUT)/gen
-include $(TICK_DRIVER_PIC_OBJS:.o=.d)

PROG_ENV_PIC_OBJ := $(TICK_DRIVER_PIC_OBJ_DIR)/src/tick/prog_env.o
-include $(PROG_ENV_PIC_OBJ:.o=.d)
BOSS_ENV_PIC_OBJ := $(TICK_DRIVER_PIC_OBJ_DIR)/src/tick/boss_env.o
-include $(BOSS_ENV_PIC_OBJ:.o=.d)

MT_ENV_LIB := $(OUT)/libhellstone_env.so
$(MT_ENV_LIB): src/tick/mt_env.c src/tick/mt_env.map include/terraria/mt_env.h \
		include/terraria/prog_env.h include/terraria/boss_env.h tests/tick_env.c \
		$(TICK_DRIVER_PIC_OBJS) $(PROG_ENV_PIC_OBJ) $(BOSS_ENV_PIC_OBJ) \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(MT_PIC_FLAGS) -shared $(TICK_INC) -Itests -o $@ src/tick/mt_env.c \
		$(TICK_DRIVER_PIC_OBJS) $(PROG_ENV_PIC_OBJ) $(BOSS_ENV_PIC_OBJ) \
		-Wl,-soname,libhellstone_env.so \
		-Wl,--version-script=src/tick/mt_env.map $(LDLIBS) -lpthread
.PHONY: mt-env-lib
mt-env-lib: $(MT_ENV_LIB)

# Native 107-pass worldgen on any seed into a tick scenario built from a
# template scenario (tests/worldgen_scen.c). Links the full worldgen
# library after the tick objects; the archive only fills what the tick
# objects leave undefined.
WORLDGEN_SCEN := $(OUT)/worldgen_scen
$(WORLDGEN_SCEN): tests/worldgen_scen.c $(TICK_DRIVER_STAMP) $(LIB) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/worldgen_sim.h src/worldgen/schema_bind.inc \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/worldgen_scen.c $(TICK_DRIVER_OBJS) $(LIB) $(LDLIBS)
.PHONY: worldgen-scen
worldgen-scen: $(WORLDGEN_SCEN)

# Early progression spine (chop, mine, place, craft) on tick scenarios.
PROGRESSION_SMOKE := $(OUT)/progression_smoke
$(PROGRESSION_SMOKE): tests/progression_smoke.c $(TICK_DRIVER_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/progression_smoke.c $(TICK_DRIVER_OBJS) $(LDLIBS)
.PHONY: progression-smoke
progression-smoke: $(PROGRESSION_SMOKE)

TICK_TAPE_PROFILE := $(OUT)/tick_tape_profile
TICK_TAPE_GPROF := $(OUT)/tick_tape_gprof

$(TICK_TAPE_PROFILE): tests/tick_tape.c src/tick/tick_profile.c $(TICK_DRIVER_LINK) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC) $(TOWN_NAMES_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DTICK_PROFILE $(TICK_INC) -I$(OUT)/gen -o $@ tests/tick_tape.c \
		src/tick/tick_profile.c $(TICK_DRIVER_LINK) $(LDLIBS)

$(TICK_TAPE_GPROF): tests/tick_tape.c $(TICK_DRIVER_LINK) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -pg -fno-omit-frame-pointer $(TICK_INC) -o $@ tests/tick_tape.c \
		$(TICK_DRIVER_LINK) $(LDLIBS)

.PHONY: tick-tape-profile tick-tape-gprof
tick-tape-profile: $(TICK_TAPE_PROFILE)
tick-tape-gprof: $(TICK_TAPE_GPROF)

$(TICK_TAPE_ASAN): tests/tick_tape.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ tests/tick_tape.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(TICK_CHECKPOINT_TEST) $(TICK_DRIVER_TEST) $(TICK_SIM_TEST) $(TICK_TAPE)

# all runs the two tick schema checks only when an input changed (the
# generators, the schema dir, the packed sections, the committed .inc
# files). `make tick-schema-check tick-sim-inc-check` still forces them.
TICK_CHECK_STAMP := $(OUT)/stamps/tick-schema-checks.ok
$(TICK_CHECK_STAMP): $(TICK_GEN) $(TICK_SIM_GEN) $(wildcard $(dir $(TICK_SCHEMA_JSON))*) \
		$(wildcard $(TICK_PACKED)/*) $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@$(MAKE) --no-print-directory tick-schema-check tick-sim-inc-check
	@mkdir -p $(@D) && touch $@

all: $(TICK_CHECK_STAMP)

tick-rewrite-check: tick-schema-check tick-sim-inc-check $(TICK_CHECKPOINT_TEST) $(TICK_CHECKPOINT_REWRITE) \
		$(TICK_CHECKPOINT_REWRITE_ASAN) $(TICK_DRIVER_TEST_ASAN) $(TICK_ACCEPT_ASAN) $(TICK_SIM_TEST_ASAN)
	$(TICK_CHECKPOINT_TEST)
	@rm -rf $(TICK_REWRITE_OUT)
	@mkdir -p $(TICK_REWRITE_OUT)
	$(TICK_CHECKPOINT_REWRITE) --out $(TICK_REWRITE_OUT)/plain
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(TICK_CHECKPOINT_REWRITE_ASAN) --out $(TICK_REWRITE_OUT)/asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(TICK_SIM_TEST_ASAN)
	@echo "PASS tick-rewrite-check"

tick-accept-fast: $(TICK_ACCEPT) $(TICK_TAPE)
	@if [ -z "$(ACCEPT_CONF)" ]; then \
		echo "FAIL ACCEPT_CONF is required"; exit 2; \
	fi
	@case "$(ACCEPT_CONF)" in \
		/*) ;; \
		*) echo "FAIL ACCEPT_CONF must be an absolute path"; exit 2;; \
	esac
	@if grep -q '^[[:space:]]*tape[[:space:]]*=' "$(ACCEPT_CONF)"; then \
		$(TICK_TAPE) --conf "$(ACCEPT_CONF)"; \
	else \
		$(TICK_ACCEPT) --conf "$(ACCEPT_CONF)"; \
	fi

tick-accept-inspect: $(TICK_ACCEPT)
	@if [ -z "$(ACCEPT_CONF)" ]; then \
		echo "FAIL ACCEPT_CONF is required"; exit 2; \
	fi
	@case "$(ACCEPT_CONF)" in \
		/*) ;; \
		*) echo "FAIL ACCEPT_CONF must be an absolute path"; exit 2;; \
	esac
	$(TICK_ACCEPT) --conf "$(ACCEPT_CONF)" --inspect

tick-tape-fast: $(TICK_TAPE)
	@if [ -z "$(ACCEPT_CONF)" ]; then \
		echo "FAIL ACCEPT_CONF is required"; exit 2; \
	fi
	@case "$(ACCEPT_CONF)" in \
		/*) ;; \
		*) echo "FAIL ACCEPT_CONF must be an absolute path"; exit 2;; \
	esac
	$(TICK_TAPE) --conf "$(ACCEPT_CONF)"

# Legal Terraria Progression RL ABI + non-teleporting scripted teacher gate.
PROG_ENV_OBJ := $(TICK_DRIVER_OBJ_DIR)/src/tick/prog_env.o
$(PROG_ENV_OBJ): src/tick/prog_env.c include/terraria/prog_env.h \
		include/terraria/client_frame.h include/terraria/player/player.h \
		include/terraria/tables/recipes.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(CFLAGS) $(TICK_INC) -MMD -MP -c $< -o $@
-include $(PROG_ENV_OBJ:.o=.d)

TEST_PROG_ACTIONS := $(OUT)/test_prog_actions
$(TEST_PROG_ACTIONS): tests/test_prog_actions.c tests/prog_teacher.h $(PROG_ENV_OBJ) \
		$(TICK_DRIVER_STAMP) include/terraria/prog_env.h include/terraria/tick_checkpoint.h \
		include/terraria/tick_sim.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/test_prog_actions.c $(PROG_ENV_OBJ) $(TICK_DRIVER_OBJS) $(LDLIBS)
.PHONY: test-prog-actions
test-prog-actions: $(TEST_PROG_ACTIONS) $(WORLDGEN_SCEN)

# Multi-seed legal progression .lbc trajectory recorder + env_mode=1 parity gate.
PROG_RECORD := $(OUT)/prog_record
$(PROG_RECORD): tests/prog_record.c tests/prog_teacher.h $(MT_ENV_LIB) $(PROG_ENV_OBJ) \
		$(TICK_DRIVER_STAMP) \
		include/terraria/mt_env.h include/terraria/prog_env.h \
		include/terraria/tick_checkpoint.h include/terraria/tick_sim.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/prog_record.c $(PROG_ENV_OBJ) $(TICK_DRIVER_OBJS) \
		$(MT_ENV_LIB) -Wl,-rpath,'$$ORIGIN' $(LDLIBS) -lpthread
.PHONY: prog-record
prog-record: $(PROG_RECORD)

# Legal Boss Gauntlet BC recorder (scripted kite teacher -> LBC1 .lbc).
BOSS_ENV_OBJ := $(TICK_DRIVER_OBJ_DIR)/src/tick/boss_env.o
$(BOSS_ENV_OBJ): src/tick/boss_env.c include/terraria/boss_env.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(dir $@)
	$(COMPILE_CC) $(CFLAGS) $(TICK_INC) -MMD -MP -c $< -o $@
-include $(BOSS_ENV_OBJ:.o=.d)

BOSS_RECORD := $(OUT)/boss_record
$(BOSS_RECORD): tools/boss_record.c $(BOSS_ENV_OBJ) $(TICK_DRIVER_STAMP) \
		include/terraria/boss_env.h include/terraria/tick_checkpoint.h \
		include/terraria/tick_sim.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tools/boss_record.c $(BOSS_ENV_OBJ) $(TICK_DRIVER_OBJS) \
		$(LDLIBS)
.PHONY: boss-record
boss-record: $(BOSS_RECORD)

TEST_MT_SNAPSHOT := $(OUT)/test_mt_snapshot
$(TEST_MT_SNAPSHOT): tests/test_mt_snapshot.c $(MT_ENV_LIB) include/terraria/mt_env.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/test_mt_snapshot.c \
		$(MT_ENV_LIB) -Wl,-rpath,'$$ORIGIN' $(LDLIBS) -lpthread
.PHONY: test-mt-snapshot
test-mt-snapshot: $(TEST_MT_SNAPSHOT)

# env_mode 2 (boss gauntlet) through libhellstone_env.so on the boss banks.
TEST_MT_BOSS := $(OUT)/test_mt_boss
$(TEST_MT_BOSS): tests/test_mt_boss.c $(MT_ENV_LIB) include/terraria/mt_env.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/test_mt_boss.c \
		$(MT_ENV_LIB) -Wl,-rpath,'$$ORIGIN' $(LDLIBS) -lpthread
.PHONY: test-mt-boss
test-mt-boss: $(TEST_MT_BOSS)
