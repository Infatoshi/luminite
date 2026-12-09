// Per-environment tick simulation state bound to one format-3 checkpoint.
//
// Typed members come from generated tick_sim_layout.inc. Load copies each
// bound checkpoint value into its member once; store copies back. Unbound
// fields stay in the retained checkpoint tree. Phase bodies must not
// allocate. No string lookups after load.

#ifndef TERRARIA_TICK_SIM_H
#define TERRARIA_TICK_SIM_H

#include <stddef.h>
#include <stdint.h>

#include "terraria/client_frame.h"
#include "terraria/light.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/worldgen_sim.h"

#include "../../src/tick/tick_sim_layout.inc"

/* AnchoredEntitiesCollection (GameContent/AnchoredEntitiesCollection.cs):
 * the sittingManager / sleepingManager anchors (src/player/sitting.c). */
enum { TR_TICK_SIT_ANCHOR_CAP = 512 };
typedef struct {
    int32_t n;
    int32_t x[TR_TICK_SIT_ANCHOR_CAP];
    int32_t y[TR_TICK_SIT_ANCHOR_CAP];
} tr_tick_anchor_list_t;

/* Main.dust slots 0..6000 (Main.maxDust + 1). */
#define TR_TICK_DUST_CUSTOM_N 6001
#define TR_TICK_DUST_N 6001

/* One Main.dust slot (Terraria.Dust, Dust.cs 19-79), typed so the tick
 * reads and writes sim->dust[] instead of the tree's collections pool.
 * tr_world_dust_typed_load fills the array from the pool at
 * tr_tick_sim_load; the store path writes it back. shader and customData
 * stay outside (presentation; the dust_custom scratch below). firstFrame
 * and dustIndex are write-only in the port (no tick-time reader) but are
 * schema fields, so they round-trip to keep the repacked pool bytes. */
typedef struct {
    uint8_t exists; /* the checkpoint pool carries an object for this slot */
    float position_x, position_y; /* Dust.position */
    float velocity_x, velocity_y; /* Dust.velocity */
    float fade_in; /* Dust.fadeIn */
    float scale; /* Dust.scale */
    float rotation; /* Dust.rotation */
    int32_t type; /* Dust.type */
    int32_t alpha; /* Dust.alpha */
    uint8_t no_gravity; /* Dust.noGravity */
    uint8_t no_light; /* Dust.noLight */
    uint8_t no_light_emittence; /* Dust.noLightEmittence */
    uint8_t active; /* Dust.active */
    uint8_t color_r, color_g, color_b, color_a; /* Dust.color */
    int32_t frame_x, frame_y, frame_w, frame_h; /* Dust.frame */
    uint8_t first_frame; /* Dust.firstFrame */
    int32_t dust_index; /* Dust.dustIndex */
} tr_tick_dust_t;

/* Main.chest typed copy (chest lane). Occupied slots only: recordings place
 * a handful of chests, the tree array is 8000 slots wide. Cap bounds the
 * tracked occupied slots; a checkpoint with more fails closed at load. */
#define TR_TICK_SIM_CHEST_CAP 256       /* occupied slots tracked per sim */
#define TR_TICK_SIM_CHEST_SLOTS 40      /* Chest.item length (Chest.cs 21) */
#define TR_TICK_SIM_CHEST_NAME_MAX 64   /* chest name bytes carried */

/* Main.sign typed copy (sign lane). Occupied slots only: the array is
 * Sign[1000] (Sign.maxSigns Sign.cs 3) and recordings hold a handful of
 * signs; the cap bounds the tracked occupied slots and a checkpoint with
 * more fails closed at load. */
#define TR_TICK_SIM_SIGN_MAX 1000      /* Sign.maxSigns (Sign.cs 3) */
#define TR_TICK_SIM_SIGN_CAP 256       /* occupied slots tracked per sim */
#define TR_TICK_SIM_SIGN_TEXT_MAX 256  /* sign text bytes carried */

typedef struct tr_tick_sign {
    int32_t index;     /* slot in Main.sign */
    int32_t x;         /* Sign.x (tile of the sign's top-left) */
    int32_t y;         /* Sign.y */
    uint8_t has_pos;   /* x and y are both ints (ReadSign matches on them) */
    uint8_t text_ok;   /* text is a string leaf (Sign.TextSign needs it) */
    uint8_t text_touched; /* TextSign rewrote the text; store refreshes it */
    uint8_t in_tree;   /* the tree slot already holds this object */
    int32_t text_len;  /* bytes in text[] when text_ok */
    char text[TR_TICK_SIM_SIGN_TEXT_MAX];
} tr_tick_sign_t;

typedef struct tr_tick_chest_item {
    uint8_t present; /* slot holds a Terraria.Item object */
    int32_t type;    /* Item.type (selftest item layout: prefix, stack, type) */
    int32_t stack;   /* Item.stack */
    int32_t prefix;  /* Item.prefix */
    int32_t net_id;  /* Item.netID (Recipe.CollectItems reads it) */
} tr_tick_chest_item_t;

typedef struct tr_tick_chest {
    int32_t index; /* slot in Main.chest */
    int32_t x;     /* Chest.x (tile of the chest's top-left) */
    int32_t y;     /* Chest.y */
    int32_t frame_counter; /* Chest.frameCounter (UpdateChestFrames Chest.cs:3418) */
    int32_t eating_animation_time; /* Chest.eatingAnimationTime */
    int32_t frame; /* Chest.frame */
    uint8_t has_name;             /* name is a non-null string */
    uint8_t name_len;             /* bytes in name[] when has_name */
    uint8_t has_items;            /* the chest has an Item[] array (Chest.cs 16) */
    char name[TR_TICK_SIM_CHEST_NAME_MAX];
    tr_tick_chest_item_t item[TR_TICK_SIM_CHEST_SLOTS];
} tr_tick_chest_t;

enum {
    TR_TICK_ERR_UNKNOWN_PHASE = 20,
    TR_TICK_ERR_UNIMPLEMENTED = 21,
    TR_TICK_ERR_SLOT = 22,
    TR_TICK_ERR_ARG = 23,
    TR_TICK_ERR_STATE = 24
};

enum {
    TR_TICK_DRAW_CAP = 16384,
    TR_TICK_BLOCK_CALLS = 4096,
    TR_TICK_SLOT_NONE = -1,
    TR_TICK_CS_MAX_PLAYERS = 255,
    TR_TICK_CS_MAX_NPCS = 200,
    TR_TICK_CS_MAX_PROJECTILES = 1000,
    TR_TICK_CS_MAX_ITEMS = 400,
    TR_TICK_CS_MAX_GORE = 600
};

/* SceneMetrics scan reuse (player/biomes.c). Used only when the caller
 * sets scene_scan_cache; valid while the checkpoint epoch matches and no
 * chunk under the scanned rectangles has a newer write generation. */
typedef struct {
    int valid;
    uint64_t ck_epoch;
    uint64_t gen;
    const uint16_t *tile_type;
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
    int32_t max_tiles_x;
    double world_surface;
    double rock_layer;
    int32_t banner_tiles;
    int32_t water_candle;
    int32_t peace_candle;
    int32_t shadow_candle;
    int32_t liquid_counts[sizeof(((tr_tick_scene_metrics_t *)0)->liquid_counts)
                          / sizeof(int32_t)];
    int32_t tile_counts[sizeof(((tr_tick_scene_metrics_t *)0)->tile_counts)
                        / sizeof(int32_t)];
} tr_tick_scene_cache_t;

/* One Main.gore slot (Terraria.Gore). Fields are the checkpoint's gore slot
 * object (schema instance fields of Terraria.Gore, all "include"); Frame is
 * Terraria.DataStructures.SpriteFrame. Slot 600 is NewGore's spare entry. */
typedef struct {
    uint8_t active; /* Terraria.Gore.active */
    uint8_t sticky; /* Terraria.Gore.sticky */
    uint8_t behind_tiles; /* Terraria.Gore.behindTiles */
    uint8_t frame_counter; /* Terraria.Gore.frameCounter */
    int32_t type; /* Terraria.Gore.type */
    int32_t real_type; /* Terraria.Gore.realType */
    int32_t time_left; /* Terraria.Gore.timeLeft */
    int32_t alpha; /* Terraria.Gore.alpha */
    float rotation; /* Terraria.Gore.rotation */
    float scale; /* Terraria.Gore.scale */
    float light; /* Terraria.Gore.light */
    float position[2]; /* Terraria.Gore.position (x, y) */
    float velocity[2]; /* Terraria.Gore.velocity (x, y) */
    float draw_offset[2]; /* Terraria.Gore.drawOffset (x, y) */
    int32_t frame_padding_x; /* Terraria.Gore.Frame.PaddingX */
    int32_t frame_padding_y; /* Terraria.Gore.Frame.PaddingY */
    uint8_t frame_column_count; /* Terraria.Gore.Frame.ColumnCount */
    uint8_t frame_row_count; /* Terraria.Gore.Frame.RowCount */
    uint8_t frame_current_column; /* Terraria.Gore.Frame._currentColumn */
    uint8_t frame_current_row; /* Terraria.Gore.Frame._currentRow */
} tr_tick_gore_t;

/* Main.liquidBuffer entries the sim holds. TR_SLIM_CAPS: 4,096 (the
 * buffer is empty in every scenario save but the liquid stress tests);
 * a world that needs more fails closed (tick_worldgen.c, liquid.c). */
#ifdef TR_SLIM_CAPS
#define TR_TICK_LIQUID_BUFFER_CAP 4096
#else
#define TR_TICK_LIQUID_BUFFER_CAP TR_WG_LIQUID_BUFFER_CAP
#endif

struct tr_tick_profile;

typedef struct tr_tick_sim {
    tr_tick_checkpoint_t *ck;
    tr_tick_world_t world;
    tr_tick_npc_t npcs[TR_TICK_SIM_NPC_CAP];
    tr_tick_item_t items[TR_TICK_SIM_ITEM_CAP];
    int32_t gore_count;
    int32_t player_count;
    int32_t npc_count;
    int32_t projectile_count;
    int32_t item_count;
    tr_rng_stream_t main_rand;
    tr_rng_stream_t gen_rand;
    tr_rng_block_t main_blocks[8];
    tr_rng_block_t gen_blocks[8];
    int32_t str_n;
    int32_t str_used;
    int32_t gen_rand_seed;
    int32_t last_seed;
    /* Main.BestiaryTracker (schema-skipped as presentation; checked through
     * the oracle's aux.jsonl hash, src/npc/bestiary.c). Credit ids are
     * indices into k_npc_credit_id (netID + 65 of the first netID with
     * that id; no pointers, so a tick_tape snapshot restores them); the
     * sets keep insertion order (C# HashSet enumeration order without
     * removals). */
    struct {
        int32_t kill_n;
        int16_t kill_id[768];
        int32_t kill_count[768];
        int32_t sight_n;
        int16_t sight_id[768];
        int32_t chat_n;
        int16_t chat_id[768];
        int32_t seen_net_n;
        int32_t seen_net_id[768];
        int32_t hitbox_n;
        int32_t hitbox[TR_TICK_SIM_PLAYER_CAP][4];
    } bestiary;
    /* Main.chest (Terraria.Chest[]; Chest.cs 8-40). Typed copy of the
     * occupied slots the tick reads: position, name, and the item slots.
     * Sparse: slot[i] is the i-th occupied tree index (null slots stay
     * tree-only until a user needs them). Load fills it from the tree in
     * tr_tick_sim_chest_load; users set dirty and tr_tick_sim_chest_store
     * writes the captured leaves back in place before any pack or digest. */
    struct {
        int32_t n;       /* Main.chest array length (capped at 8000) */
        int32_t used;    /* occupied slots tracked (<= TR_TICK_SIM_CHEST_CAP) */
        uint8_t dirty;   /* typed table changed; store writes back */
        tr_tick_chest_t slot[TR_TICK_SIM_CHEST_CAP];
    } chest;
    /* Main.sign (Terraria.Sign[]; Sign.cs 3-71). Terraria.Sign is
     * {x, y, text} (Sign.cs 5-9) and Main.sign is a Sign[1000]
     * (Sign.maxSigns Sign.cs 3). Typed copy of the occupied slots: position
     * and text. Load fills it from the tree in tr_tick_sim_sign_load;
     * writers set dirty and tr_tick_sim_sign_store writes the entries back
     * in place before any pack or digest. Slots the tick claims
     * (Sign.ReadSign CreateIfMissing Sign.cs 46-56) are built in the tree
     * at store, so the tick never touches the tree value. */
    struct {
        int32_t n;        /* Main.sign array length (capped at 1000) */
        int32_t used;     /* occupied slots tracked (<= TR_TICK_SIM_SIGN_CAP) */
        uint8_t present;  /* the tree field is an array */
        uint8_t dirty;    /* typed table changed; store writes back */
        tr_tick_sign_t slot[TR_TICK_SIM_SIGN_CAP];
        /* Bit set = the tree slot is null (Sign.ReadSign claims the first
         * null slot Sign.cs 46-56; KillSign would set one back, but it is
         * unimplemented). */
        uint8_t null_mask[(TR_TICK_SIM_SIGN_MAX + 7) / 8];
        /* Template identity for objects built at store time: the first
         * object of the loaded array aliases its field names (Sign.cs
         * 46-56). Every Sign object carries the same names and type name,
         * so the copy keeps the encoded bytes identical. */
        const char **template_names;
        const char *template_type;
        int32_t template_type_len;
    } sign;
    /* CreativePowers.DifficultySliderPower (CreativePowers.cs 892-915):
     * port-only probe state (tick_tape probe.difficulty), not schema
     * backed. Unlocked 0 keeps the ScaleStats strength at 1. */
    struct {
        float value;
        uint8_t unlocked;
    } difficulty_slider;
    /* probe.gamemode: port-only Main.GameMode override (-1 = the scenario
     * checkpoint's identity). */
    int32_t game_mode_override;
    /* probe.guide: port-only Main.guideItem.type override (0 = the scenario
     * checkpoint's identity, which find_recipes reads from the retained
     * tree; Recipe.FindRecipes Recipe.cs:455). */
    int32_t guide_item_override;
    /* Player.talkNPC is schema-skipped (compiler-generated backing field).
     * GetUninitializedObject restore leaves the int at 0. tick_accept may
     * override via talk_npc. */
    int32_t player_talk_npc[TR_TICK_SIM_PLAYER_CAP];
    /* Player.damageData[].attackSpeed (Player.TML.cs 259) per vanilla
     * DamageClass type id 0-9. damageData is schema-skipped; ResetEffects
     * rebuilds it (ResetDamageClassData Player.TML.cs 208). 0 reads as the
     * DamageClassData default 1 (src/player/attack_speed.c). */
    float player_attack_speed[TR_TICK_SIM_PLAYER_CAP][10];
    /* Main.CurrentFrameFlags.HadAnActiveInteractibleProjectile (static,
     * schema-skipped): cleared before the projectile loop (Main.cs 15374),
     * set by Chester / money trough / void lens AI. */
    int had_active_interactible_projectile;
    /* Main.instance.SpelunkerProjectileHelper runtime state (schema-skipped,
     * SpelunkerProjectileHelper.cs 3-56): _frameCounter and _positionsChecked.
     * _clampBox is recomputed from the world each frame; _tilesChecked is a
     * per-sim pool bitmap (id 32). Only the helper's dust and RNG draws reach
     * the digest. Zero-initialised with the sim. */
    struct {
        int32_t frame_counter;
        int32_t positions_n;
        tr_tick_vec2_t positions[64];
    } spelunker_helper;
    /* Player.piggyBankProjTracker.ProjectileLocalIndex per player (struct,
     * schema "empty object layout"). The checkpoint restore leaves the
     * struct at default(TrackedProjectileReference), index 0, so a restored
     * player tracks projectile slot 0 (IsTracking compares whoAmI only,
     * TrackedProjectileReference.cs). Clear (index -1) runs in
     * HandleBeingInChestRange, which a film-controlled player skips
     * (Player.cs:20543), and in the dresser arm of TileInteractionsUse;
     * Set only in Main.TryInteractingWithMoneyTrough (a right-click on the
     * pet while drawing). Zero-initialised with the sim. */
    int32_t piggy_tracker_index[TR_TICK_SIM_PLAYER_CAP];
    /* Player.voidLensChest.ProjectileLocalIndex per player, mirroring
     * piggyBankProjTracker above (TrackedProjectileReference, schema "empty
     * object layout"). Clear (index -1) runs in HandleBeingInChestRange and
     * in the dresser arm of TileInteractionsUse; Set only in
     * Main.TryInteractingWithVoidLens. Zero-initialised with the sim. */
    int32_t void_lens_index[TR_TICK_SIM_PLAYER_CAP];
    /* Projectile.DamageType (TML class, schema-skipped) as the vanilla
     * DamageClass type id, and OriginalCritChance / OriginalArmorPenetration
     * (Projectile.TML.cs 93, 119-137). A restored projectile reads 0, the
     * Default class the step harness assigns; SetDefaults and
     * ApplyStatsFromSource fill them for projectiles spawned in the run. */
    /* Mount._mountSpecificData DrillMountData (Mount.cs 19-49), schema-
     * skipped: has = 0 is the null a restored mount reads. */
    struct {
        int has;
        float diode_rotation_target;
        float diode_rotation;
        float outer_ring_rotation;
        struct {
            int16_t x;
            int16_t y;
            int32_t cooldown;
            int32_t last_purpose;
        } beams[8];
        int32_t beam_cooldown;
        tr_tick_vec2_t crosshair;
    } mount_drill[TR_TICK_SIM_PLAYER_CAP];
    /* Mount._mountSpecificData as the bool mounts 44/45 keep (Mount.cs 2983-2992,
     * 3037-3046): null reads as false; SetMount and Dismount
     * null it (Mount.cs 4689, 4730). */
    int8_t mount_specific_flag[TR_TICK_SIM_PLAYER_CAP];
    /* Player.PotionDelayModifier (Player.TML.cs:101), schema-skipped. Only
     * its Multiplicative varies in vanilla (1, or 0.75 with pStone); the
     * zero-initialised slot of a restored player reads as Default (1x). */
    float potion_delay_mult[TR_TICK_SIM_PLAYER_CAP];
    float potion_delay_old_mult[TR_TICK_SIM_PLAYER_CAP];
    /* Main.CurrentFrameFlags (Main.cs 106-116), schema-skipped: active and
     * fully asleep players counted in the player loop (Main.cs 15238-15254),
     * AnyActiveBossNPC from the NPC loop (15333-15348). The boss flag is
     * read by the next frame's players; ready = 0 means "not yet computed"
     * and the first reader scans the restored NPCs. */
    int32_t frame_active_players;
    int32_t frame_sleeping_players;
    int frame_any_active_boss_npc;
    int frame_any_active_boss_ready;
    int8_t proj_damage_class[TR_TICK_SIM_PROJECTILE_CAP];
    /* Main.travelShop (Chest.SetupTravelShop). The tick schema skips it
     * (LuminiteTickSchema's "Shop" name rule); tick_tape compares it with
     * the oracle's aux.jsonl hash (strip 0096) once SetupTravelShop has run
     * in the replay (travel_shop_set): before that the oracle holds the roll
     * Main.Initialize made at process boot (Main.cs 5970), which no
     * checkpoint carries. */
    int32_t travel_shop[40];
    uint8_t travel_shop_set;
    /* PortalHelper.PortalCooldownForPlayers (static, uncaptured; zero at
     * oracle boot). Decremented once per Main.DoUpdate by UpdatePortalPoints
     * (PortalHelper.cs 64-67); kept lazily against Main._gameUpdateCount at
     * portal_cd_stamp (src/projectile/portal.c). */
    int32_t portal_cooldown_players[256];
    uint32_t portal_cd_stamp;
    int32_t proj_original_crit[TR_TICK_SIM_PROJECTILE_CAP];
    int32_t proj_original_armor_pen[TR_TICK_SIM_PROJECTILE_CAP];
    /* Player.damageData[].critChance minus its SetDefaultStats value (Generic
     * starts at 4, VanillaDamageClasses.cs 28), so all-zero is the reset
     * state (src/player/attack_speed.c). */
    float player_crit_bonus[TR_TICK_SIM_PLAYER_CAP][10];
    /* Player.damageData[].armorPen (DamageClassData.cs), schema-skipped;
     * 0 after ResetEffects (src/player/attack_speed.c). */
    float player_armor_pen[TR_TICK_SIM_PLAYER_CAP][10];
    /* Player.damageData[].damage StatModifier (DamageClassData.cs), schema-
     * skipped: set = 0 reads as StatModifier.Default; ResetEffects sets it
     * (src/player/attack_speed.c). */
    struct {
        float additive;
        float multiplicative;
        float flat;
        float base;
        int set;
    } player_damage[TR_TICK_SIM_PLAYER_CAP][10];
    /* Player.arrowDamage / bulletDamage / specialistDamage StatModifiers
     * (Player.cs 1644-1646), reset in ResetEffects (Player.cs 15639). */
    struct {
        float additive;
        float multiplicative;
        float flat;
        float base;
        int set;
    } player_ammo_damage[TR_TICK_SIM_PLAYER_CAP][3];
    /* Player.damageData[].knockback StatModifier (DamageClassData.cs),
     * schema-skipped, reset with the damage modifiers in ResetEffects. */
    struct {
        float additive;
        float multiplicative;
        float flat;
        float base;
    } player_knockback[TR_TICK_SIM_PLAYER_CAP][10];
    /* Player.honeyCombItem / starCloakItem / boneGloveItem /
     * brainOfConfusionItem (unbound Item references): the equipped item
     * type, 0 for null. ResetEffects clears all four (Player.cs 15614,
     * 15825, 15914, 15957). */
    int32_t player_honey_comb_item[TR_TICK_SIM_PLAYER_CAP];
    int32_t player_star_cloak_item[TR_TICK_SIM_PLAYER_CAP];
    int32_t player_bone_glove_item[TR_TICK_SIM_PLAYER_CAP];
    int32_t player_brain_of_confusion_item[TR_TICK_SIM_PLAYER_CAP];
    /* Player.ItemUsesThisAnimation (TML Player.TML.cs 609): the TML
     * auto-property backing field is not in the checkpoint schema, so the
     * counter lives here and restores 0 (Player.cs 3088, 3147). */
    int32_t player_item_uses_this_animation[TR_TICK_SIM_PLAYER_CAP];
    /* starCloakItem_{starVeil,beeCloak,manaCloak}OverrideItem types
     * (Player.cs 15915-15917). */
    int32_t player_star_cloak_override[TR_TICK_SIM_PLAYER_CAP][3];
    /* Player.equippedWings (unbound Item reference) as the item type, 0
     * for null; cleared in ResetEffects and UpdateDead (Player.cs 15902,
     * 14564). */
    int32_t player_equipped_wings[TR_TICK_SIM_PLAYER_CAP];
    /* Player.statDefense (DefenseStat, Player.TML.Hurt.cs 264) and
     * Player.DefenseEffectiveness (Player.cs 1292): schema-skipped value
     * types. All-zero is C# default(DefenseStat), which reads as 0 the way
     * a restored player does; ResetEffects sets DefenseStat.Default
     * (src/player/defense.c). */
    struct {
        int32_t positive;
        int32_t negative;
        float additive_bonus;
        float final_multiplier;
        float effectiveness;
    } player_defense[TR_TICK_SIM_PLAYER_CAP];
    /* player.Craft reads this the way talk_npc is applied: tick_accept
     * copies conf `craft` before the phase. Recipe result item id. */
    int32_t craft_item_id;
    /* Star.starfallBoost is static and schema-skipped: 1 at load
     * (Star.cs 21), rolled by Star.NightSetup (Star.cs 25). */
    float starfall_boost;
    char err[512];
    uint64_t pack_fp_player[TR_TICK_SIM_PLAYER_CAP];
    uint64_t pack_fp_npc[TR_TICK_SIM_NPC_CAP];
    uint64_t pack_fp_proj[TR_TICK_SIM_PROJECTILE_CAP];
    uint64_t pack_fp_item[TR_TICK_SIM_ITEM_CAP];
    int pack_fp_ready;
    /* 1 while tr_tick_run_in_world is on the stack. Isolated projectile
     * steps emulate the DamageType NRE wipe at Projectile.cs 13552;
     * in-world tape RepairMinionRuntimeState so Update continues. */
    int in_world_tick;
    /* Bumped by each tr_tick_sim_store (debug: tick_tape ck_poison). */
    uint32_t store_epoch;
    /* 1 when PinTickIdentity nulls _projectilesToInteractWith so
     * Player.Update aborts at 21230. Skip ResetEffects writes that
     * only run after that site. */
    int player_update_abort;
    /* 1 for player_update = full tapes: Player.Update runs to the end
     * (player_update_full.c), ItemCheck and GrabItems inside it. */
    int player_update_full;
    /* 1 for abort tapes (oracle strip 0123): abort mode models a dedicated
     * server, which runs netMode 2, so Gore.NewGore and CombatText.NewText
     * return before any Main.rand draw (Gore.cs 1094, CombatText.cs 44).
     * The tape itself runs netMode 0; tr_tick_cosmetic_server reads both. */
    int server_cosmetics;
    /* 1 for abort tapes recorded at oracle strip 0131 or later (tape.json
     * "server_particles": 1): ParticleOrchestrator.SpawnParticlesDirect
     * spawns nothing, as on a dedicated server (netMode 2,
     * ParticleOrchestrator.cs 59). Read through tr_tick_particle_server. */
    int server_particles;
    /* 1 for the client-faithful full mode (oracle strip 0083): the
     * LightingEngine ExportMetrics state runs SceneMetrics.ScanAndExportToMain
     * (LightingEngine.cs:79-87, src/player/biomes.c). The state counter and
     * its phase are src/tick/client_frame.c's; tr_client_frame_start sets
     * this. */
    int client_scene_scan;
    /* 1 + PlayerDeathReason.ByOther index for the next Player.KillMe, set
     * by a Hurt caller with a known source (0 fell, 2 lava). 0 keeps the
     * original ByOther(8) burned body. Reset after each KillMe. */
    int32_t death_other_reason_plus1;
    /* 1 + the NPC slot for a PlayerDeathReason.ByNPC KillMe (DeathSource.NPC
     * text, no ByOther draw). 0 when the source is not an NPC. */
    int32_t death_npc_plus1;
    /* 1 + the projectile type and 1 + the player index of a
     * PlayerDeathReason.ByProjectile KillMe (DeathSource.Projectile or
     * DeathSource.Player text). 0 when the source is not a projectile. */
    int32_t death_proj_plus1;
    int32_t death_proj_player_plus1;
    /* Strip 0081 LuminiteTickHarness.FilmQuickKeys: the tape uses a
     * quickheal/quickmana/quickbuff/mount/throw key somewhere, so the full
     * Player.Update runs ApplyFilmQuickKeys. QuickBuffHeld for this tick. */
    int film_quick_keys;
    /* Strip 0119 LuminiteTickHarness.FilmDoubleTap: tape.json
     * "film_double_tap": 1 runs the cardinal double-tap / hold-down step
     * (Player.cs 20733-20772) for the film player. */
    int film_double_tap;
    int film_quick_buff_held;
    tr_ck_field_t *world_bind_fp[TR_TICK_SIM_WORLD_BOUND];
    uint64_t world_proj_id_fp;
    int world_proj_id_fp_ready;
    /* 1 to reuse the SceneMetrics scan across ticks (tape and env
     * runners). Lane tests leave it 0 and scan every call. */
    int scene_scan_cache;
    /* 1 runs the client frame's waterfall walk (WaterfallManager.FindWaterfalls
     * and the light-only part of DrawWaterfall, src/tick/waterfall.c). Oracle
     * strip 0109 records it; tick_tape key waterfall_lights, default 1. */
    int waterfall_lights;
    /* 1 runs the client frame's real skies (strip 0107, src/tick/client_skies.c):
     * SkyManager activation from Player.UpdateBiomes and CheckMonoliths,
     * SkyManager.Update, ProcessTileColor into Main.tileColor, and the
     * CreditsRollSky length. On since 0107 is live; tick_tape client_skies. */
    int client_skies;
    /* 1 replays DoDraw's draw-time state writes (oracle strip 0125,
     * src/projectile/draw_writes.c, called from the client frame): aiStyle 20
     * spike-ball rotation, baby bird and Stardust Dragon draw-cache writes,
     * DrawProj itemRotation. Default 0; tick_tape sets it for 0125 tapes. */
    /* 2 for tapes at oracle 0132 (tape.json "draw_writes": 2): also the
     * player draw's held-projectile pass (PlayerDrawLayers.DrawHeldProj). */
    int draw_writes_0125;
    /* 1 runs Main.DrawDust's deactivations in the client frame's draw: a
     * dust outside the cull rectangle or lit Color.Black goes inactive
     * (strip 0125, src/tick/dust_update.c). Off until 0125 is live;
     * tick_tape draw_dust_kill. */
    int draw_dust_kill;
    struct {
        uint8_t active[10];     /* CustomSky._isActive */
        float fade[10];         /* _fadeOpacity */
        int32_t ml_index[2];    /* MoonLordSky._moonLordIndex (skies 0, 1) */
        int8_t order[10];       /* SkyManager._activeSkies, first to last */
        int32_t order_n;
    } skies;
    struct {
        int32_t find_count;   /* WaterfallManager.findWaterfallCount */
        int32_t count;        /* currentMax */
        int32_t x[1000], y[1000], type[1000];
    } waterfall;
    tr_tick_scene_cache_t scene_cache;
    /* 1 applies Journey mode's world tile update rate at 0
     * (CreativePowers.ModifyWorldTileUpdateRate) in UpdateTimeRate: no
     * random tile updates. Off (0) on every verified path. */
    int tile_updates_frozen;
    /* RL arena option (tick_env --arena 1), off (0) on every verified
     * path: right after NPC.SpawnNPC, deactivate every NPC with a
     * catchItem (critters), so a critter never runs AI_007 and never
     * meets a sword. The spawn's Main.rand draws are kept. */
    int arena_despawn_critters;
    /* RL arena option (oracle strip 0112, tape key arena.spawns = 0;
     * tick_env --spawns 0): no natural NPC spawning. NPC.SpawnNPC's
     * per-player loop skips the player right before its IsJourneyMode
     * block and SlimeRainSpawns returns at the same point (spawn_npc.c),
     * the Journey spawn slider's disabled stop in every game mode.
     * NPC.NewNPC from scenarios and NPC AIs is untouched. 0 off. */
    int arena_no_spawns;
    /* Oracle tape key arena.liquid = 0 (the RL arena): WorldGen.UpdateWorld
     * skips Liquid.UpdateLiquid (update_world.c), liquids stay frozen. */
    int arena_liquid_off;
    /* Opt-in RL fast-path knobs (default 0 = exact Terraria; fail-closed in
     * eval_mode == 1 via mt_env). */
    int rl_liquid_radius; /* 0 = full exact, >0 = radial tiles around player, <0 = off */
    int rl_skip_dust;     /* 0 = exact dust, 1 = skip dust simulation/spawning */
    int rl_skip_dirty;    /* 0 = exact dirty tracking, 1 = skip tr_tick_mark_tile_dirty */
    /* 0 = exact client frame; 1 = skip the presentation-only client passes
     * (light scan/blur/present and its log, per-frame lights, waterfall
     * find/draw, SkyManager.Update). The camera, SceneMetrics, mouse and
     * interface state keep running. Lighting.GetColor reads zero, as on
     * dedServ (gold critter sparkle draws, waterfall dust differ). */
    int rl_skip_light;
    /* Optional: run fn(arg, i) for i in [0, n) on worker threads and
     * return when all are done (tick_tape sets the state log's pool).
     * NULL runs them in order. Store fingerprints entity slots with it. */
    void (*par_for)(void *ud, int32_t n, void (*fn)(void *arg, int32_t i), void *arg);
    void *par_ud;
    /* Client-faithful full mode (oracle strip 0083), src/tick/client_frame.c. */
    tr_client_frame_t client;
    /* Main._ambientWindSys (GameContent/AmbientWindSystem.cs), outside the
     * schema: its private UnifiedRandom (seeded by strip 0088), the airborne
     * cloud spots and the update counter. src/tick/ambient_wind.c. */
    tr_rng_stream_t ambient_wind_rand;
    int ambient_wind_seeded;
    int32_t ambient_wind_updates;
    int32_t ambient_wind_spot_n;
    int32_t ambient_wind_spot[64][2];
    /* The 0083 client frame's light map (src/tick/light.c). */
    tr_light_t light;
    /* Main.dust[slot].customData, outside the state schema (kind
     * TR_DUST_CUSTOM_* and its value), src/tick/dust_update.c. Per sim and
     * zeroed by tr_tick_sim_load, so a process running several sims does
     * not carry one run's customData into the next. */
    struct {
        uint8_t kind[TR_TICK_DUST_CUSTOM_N];
        uint8_t player[TR_TICK_DUST_CUSTOM_N];
        int16_t npc[TR_TICK_DUST_CUSTOM_N];
        float f[TR_TICK_DUST_CUSTOM_N];
        float v[TR_TICK_DUST_CUSTOM_N][2];
    } dust_custom;
    /* Typed Main.dust (tr_tick_dust_t above): loaded from the tree's
     * collections pool by tr_world_dust_typed_load, written back at store. */
    tr_tick_dust_t dust[TR_TICK_DUST_N];
    int32_t dust_pool_n; /* load-time pool length (Main.dust array bound) */
    /* Main.liquid and Main.liquidBuffer (Liquid.cs 13-14: liquid is
     * Liquid[maxLiquid] = 25000, liquidBuffer is LiquidBuffer[maxLiquidBuffer]
     * = 50000), typed so the tick never reads or writes the work-section
     * tree arrays by name. tr_tick_sim_load copies the tree arrays in once;
     * tr_tick_sim_store copies them back before the statelog or digest
     * encodes the checkpoint (src/tick/tick_checkpoint.c readers). n and
     * buf_n are the tree array lengths at load; every access and the store
     * fail closed outside them. */
    struct {
        tr_worldgen_liquid_t arr[TR_WG_LIQUID_CAP];
        tr_worldgen_liquid_buffer_t buf[TR_TICK_LIQUID_BUFFER_CAP];
        int32_t n;
        int32_t buf_n;
    } liquid_state;
    /* Whether the last GrowTree / GrowPalmTree / TryGrowingTreeByType grew a
     * tree (AttemptToGrowTreeFromSapling's flag; WorldGen.cs 53801). */
    int32_t tree_grown;
    /* Main.sittingManager / Main.sleepingManager anchors. Player anchors
     * are cleared at the player loop (Main.cs 15234-15236), NPC anchors at
     * the NPC loop, so a player reads the previous tick's NPC anchors: sim
     * state, kept here (not in a static) so sims stepped on one thread or
     * on many never see each other's anchors. */
    tr_tick_anchor_list_t sit_players;
    tr_tick_anchor_list_t sit_npcs;
    tr_tick_anchor_list_t sit_sleepers;
    /* Item types SetDefaults'd during the run that carry the TML
     * consumeAmmoOnFirstShotOnly / consumeAmmoOnLastShotOnly properties
     * (src/item/item_new.c tr_item_ammo_prop_fresh); zero at load. */
    uint8_t ammo_prop_fresh[TR_ITEM_DEFAULTS_COUNT];
    /* Item types SetDefaults'd during the run that carry the TML
     * attackSpeedOnlyAffectsWeaponAnimation property (Item.TML.cs 81, 307;
     * skipped by checkpoint schema); zero at load. */
    uint8_t attack_speed_anim_prop_fresh[TR_ITEM_DEFAULTS_COUNT];
    /* Main.combatText[100] (CombatText.cs 42-177): presentation-skipped, so
     * every slot restores inactive. Tracking slot lifetime matches the 100-cap
     * early return before Main.rand draws when all 100 slots are active. */
    struct {
        uint8_t active;
        uint8_t crit;
        uint8_t dot;
        int32_t life_time;
        float scale;
    } combat_text[100];
    /* Per-sim buffers (tr_tick_sim_pool). */
    void *pool_ptr[64];
    size_t pool_size[64];
    /* NULL (the default): pools are calloc'd. Set (before load) to carve
     * pools from this arena instead, so a sim, its checkpoint and its pools
     * share one memory image (tests/tick_mt_bench.c clones such images). */
    tr_ck_arena_t *pool_arena;
    /* NULL (the default): runtime subsystem profiler disabled (single
     * predicted not-taken branch, zero overhead). Set to accumulate
     * CLOCK_MONOTONIC nanosecond totals per tick phase (tick_profile.h). */
    struct tr_tick_profile *profile;
    /* Large arrays, last. The GPU env on branch gpu (FP_SIM_SHARED) kept
     * everything up to the end of players[0] per env and mapped the 2 MB
     * pieces after it to one copy shared by all envs: the empty player
     * slots (one player in single player) and the RNG draw logs, which the
     * device never writes. Projectiles, gores and the interned strings
     * (written by deaths, NPC names, set bonuses) stay per env. */
    tr_tick_projectile_t projectiles[TR_TICK_SIM_PROJECTILE_CAP];
    /* Main.gore (Terraria.Gore[601], Main.maxGore + 1 spare slot 600),
     * loaded once per tr_tick_sim_load from the checkpoint tree. */
    tr_tick_gore_t gores[TR_TICK_CS_MAX_GORE + 1];
    int32_t str_off[TR_TICK_SIM_STR_CAP];
    int32_t str_len[TR_TICK_SIM_STR_CAP];
    char str_buf[TR_TICK_SIM_STR_BYTES];
    tr_tick_player_t players[TR_TICK_SIM_PLAYER_CAP];
    tr_rng_call_t main_draws[TR_TICK_DRAW_CAP];
    tr_rng_call_t gen_draws[TR_TICK_DRAW_CAP];
} tr_tick_sim_t;

/* Main.projectileIdentity[owner][identity] for owner 0 or 255 (the rows the
 * sim keeps); NULL for any other owner or identity, which callers fail
 * closed on (tick_sim.c). */
int32_t *tr_tick_proj_identity(tr_tick_sim_t *sim, int32_t owner, int32_t identity);

/* Gore.NewGore / CombatText.NewText's netMode == 2 early return, which abort
 * tapes take as a dedicated server would (oracle strip 0123). */
static inline int tr_tick_cosmetic_server(const tr_tick_sim_t *sim)
{
    return sim->world.net_mode == 2 || sim->server_cosmetics;
}

/* CombatText.NewText (CombatText.cs 42-98): allocates the first inactive slot
 * in sim->combat_text[0..99] and runs the Main.rand draws; returns without
 * drawing if netMode == 2 (or server_cosmetics) or all 100 slots are active. */
static inline void tr_combat_text_new(tr_tick_sim_t *sim, int32_t width, int32_t height,
                                      int dramatic, int dot, uint32_t site_x,
                                      uint32_t site_y, uint32_t site_crit)
{
    int32_t i;
    int32_t xspan;
    int32_t yspan;

    if (!sim || tr_tick_cosmetic_server(sim))
        return;
    for (i = 0; i < 100; i++) {
        if (sim->combat_text[i].active)
            continue;
        sim->combat_text[i].active = 1;
        sim->combat_text[i].scale = 0.0f;
        sim->combat_text[i].life_time = 60;
        sim->combat_text[i].crit = dramatic ? 1u : 0u;
        sim->combat_text[i].dot = dot ? 1u : 0u;
        xspan = (int32_t)((double)width * 0.5);
        yspan = (int32_t)((double)height * 0.5);
        (void)tr_rng_next_range(&sim->main_rand, -xspan, xspan + 1, site_x);
        (void)tr_rng_next_range(&sim->main_rand, -yspan, yspan + 1, site_y);
        if (dramatic) {
            sim->combat_text[i].life_time *= 2;
            (void)tr_rng_next_range(&sim->main_rand, -25, 26, site_crit);
        }
        if (dot)
            sim->combat_text[i].life_time = 40;
        return;
    }
}

/* ParticleOrchestrator.SpawnParticlesDirect's netMode != 2 gate, which abort
 * tapes recorded at oracle 0131 or later take as a dedicated server would.
 * Gate every port of a Spawn_* body (its Main.rand draws and dust) on it. */
static inline int tr_tick_particle_server(const tr_tick_sim_t *sim)
{
    return sim->world.net_mode == 2 || sim->server_particles;
}

void tr_tick_sim_init(tr_tick_sim_t *sim);

/* Per-sim storage for module state that must outlive one call: checkpoint
 * tree backing storage (values a tr_ck_value_t points into after the call
 * returns), trail buffers, caches. A file-scope static would be shared by
 * every sim in the process (tick_accept --batch, tick_env's many envs) and
 * survive a sim's reuse; a pool block belongs to one sim.
 *
 * tr_tick_sim_pool(sim, id, size) returns this sim's block for id, zeroed
 * and allocated on the first call (one allocation per id per sim, not per
 * call, so it is fine inside a phase), the same block afterwards. A
 * different size for the same id, or an allocation failure, returns NULL:
 * fail closed. Blocks persist across tr_tick_sim_load (a reload rebuilds
 * the tree and rewrites them). tr_tick_sim_free_pools frees every block;
 * call it before tr_tick_sim_init or memset reuses or discards a sim that
 * may have pools. With sim->pool_arena set, blocks come zeroed from that
 * arena and free_pools only forgets them. Ids by owner, so lanes never
 * collide:
 *   0-7 harness2, 8-23 world, 24-39 npc-combat (and critters),
 *   40-55 player-full, 56-63 client-world. */
enum { TR_TICK_SIM_POOL_IDS = 64 };
void *tr_tick_sim_pool(tr_tick_sim_t *sim, int id, size_t size);
/* Growable variant of tr_tick_sim_pool: returns this sim's block for id with
 * at least min_size bytes, preserving existing bytes and zeroing the tail.
 * Heap mode uses realloc; arena mode carves a new 64-byte-aligned block from
 * sim->pool_arena and copies the old bytes. Returns NULL on failure without
 * disturbing the existing block. */
void *tr_tick_sim_pool_grow(tr_tick_sim_t *sim, int id, size_t min_size);
void tr_tick_sim_free_pools(tr_tick_sim_t *sim);

/* LuminiteTickStep.RepairOneProjectileDamageType: the tape harness calls it
 * after tr_tick_sim_load, before tick 1. */
void tr_tick_sim_repair_projectile_damage_types(tr_tick_sim_t *sim);
int tr_tick_sim_load(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint);
int tr_tick_sim_store(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint);
/* Main.chest typed copy (chest lane): load fills sim->chest from the
 * checkpoint tree at the end of tr_tick_sim_load; store writes the captured
 * leaves back in place before any pack or digest (only when dirty). */
int tr_tick_sim_chest_load(tr_tick_sim_t *sim);
int tr_tick_sim_chest_store(tr_tick_sim_t *sim);
/* Re-capture one Main.chest slot into the typed copy after a tree-side
 * write (chest lane: tree writers keep the typed copy coherent). */
int tr_tick_sim_chest_recapture(tr_tick_sim_t *sim, int32_t index);
/* Typed-copy lookup by Main.chest index: the occupied slot with that index,
 * or NULL when the slot is null in the tree (Chest.cs 8-40). */
tr_tick_chest_t *tr_tick_sim_chest_at(tr_tick_sim_t *sim, int32_t index);
/* PurgeDD2EnergyCrystals over one world chest (Player.cs:25360-25393):
 * Etherian Mana (3822) in Chest.item turns to air. Decides on the typed
 * copy, writes the tree item object once per firing, mirrors the typed
 * slot and marks the chest dirty. */
int tr_tick_sim_chest_purge_dd2(tr_tick_sim_t *sim, int32_t index);
/* Main.sign typed copy (sign lane): load fills sim->sign from the
 * checkpoint tree at the end of tr_tick_sim_load; store writes the captured
 * entries back in place before any pack or digest (only when dirty). */
int tr_tick_sim_sign_load(tr_tick_sim_t *sim);
int tr_tick_sim_sign_store(tr_tick_sim_t *sim);
/* Typed-copy lookup by Main.sign index: the occupied slot with that index,
 * or NULL when the slot is null in the tree (Sign.cs 3-71). */
tr_tick_sign_t *tr_tick_sim_sign_at(tr_tick_sim_t *sim, int32_t index);
/* Sign.ReadSign CreateIfMissing (Sign.cs 46-56): claim the first null slot
 * for a sign at (x, y) and return its index. The tree object is built at
 * store, so the caller must mark the field for repack. */
int tr_tick_sim_sign_claim(tr_tick_sim_t *sim, int32_t x, int32_t y,
                           int32_t *out);
/* Debug: overwrite every typed-backed checkpoint value of the world and the
 * active players, NPCs, projectiles and items with sentinels (ints
 * 0x5A..., floats NaN, bools 0xA5). Code that reads those values from the
 * checkpoint objects instead of the typed fields then sees garbage; the
 * next tr_tick_sim_store rewrites them all. */
enum {
    TR_CK_POISON_WORLD = 1,
    TR_CK_POISON_PLAYERS = 2,       /* player fields other than item layouts */
    TR_CK_POISON_PLAYER_ITEMS = 4,  /* inventory, armor, dye, misc ... */
    TR_CK_POISON_NPCS = 8,
    TR_CK_POISON_PROJECTILES = 16,
    TR_CK_POISON_ITEMS = 32,
    TR_CK_POISON_ALL = 63
};
int tr_tick_sim_poison(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint, int mask);
int32_t tr_tick_sim_poison_residue(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint);

int tr_tick_sim_fail(tr_tick_sim_t *sim, int code, const char *fmt, ...);

int tr_tick_sim_intern(tr_tick_sim_t *sim, const char *ptr, int32_t len, int32_t *out);

/* Set *slot to "" without growing the string pool when it already is ""
 * (interning on every reset filled the pool on long tapes). */
static inline int tr_tick_sim_intern_empty(tr_tick_sim_t *sim, int32_t *slot)
{
    if (*slot >= 0 && *slot < sim->str_n && sim->str_len[*slot] == 0)
        return 0;
    return tr_tick_sim_intern(sim, "", 0, slot);
}

/* Write one Item object in the checkpoint tree from a typed item. */
int tr_tick_sim_store_item(tr_tick_sim_t *sim, tr_ck_value_t *obj, const tr_tick_item_t *it);
tr_ck_value_t *tr_tick_sim_world_field(tr_tick_sim_t *sim, const char *name);
tr_ck_value_t *tr_tick_sim_player_inventory_item(tr_tick_sim_t *sim, int32_t player_slot,
                                                int32_t inv_slot);
int tr_tick_sim_load_item_object(tr_tick_sim_t *sim, tr_ck_value_t *obj, tr_tick_item_t *dst);
int tr_tick_sim_store_item_object(tr_tick_sim_t *sim, const tr_tick_item_t *src, tr_ck_value_t *obj);

/* Mirror the checkpoint's Main.gore[slot] object into the typed sim->gores
 * slot (tr_tick_sim_load fills the whole pool; the gore creation path calls
 * this after tree writes while the tree is still the live copy). */
void tr_tick_gore_slot_load(tr_tick_sim_t *sim, int32_t slot);

/* Typed sim->gores[slot] (NULL out of range); tick-time gore reads and
 * writes go through this pool, the tree only sees store_gore_state. */
tr_tick_gore_t *tr_tick_gore_slot(tr_tick_sim_t *sim, int32_t slot);

int tr_tick_phase_time(tr_tick_sim_t *sim);
int tr_tick_phase_weather(tr_tick_sim_t *sim);

int32_t tr_tick_sim_world_bound(void);
int32_t tr_tick_sim_world_unbound(void);
int32_t tr_tick_sim_player_bound(void);
int32_t tr_tick_sim_player_unbound(void);
int32_t tr_tick_sim_npc_bound(void);
int32_t tr_tick_sim_npc_unbound(void);
int32_t tr_tick_sim_projectile_bound(void);
int32_t tr_tick_sim_projectile_unbound(void);
int32_t tr_tick_sim_item_bound(void);
int32_t tr_tick_sim_item_unbound(void);
int32_t tr_tick_sim_unbound_count(void);

/* The real skies under strip 0107 (src/tick/client_skies.c), behind
 * sim->client_skies. */
void tr_client_skies_reset(tr_tick_sim_t *sim);
void tr_client_skies_update_biomes(tr_tick_sim_t *sim, const tr_tick_player_t *p);
void tr_client_skies_check_monoliths(tr_tick_sim_t *sim, int32_t active_monolith_type);
void tr_client_skies_update(tr_tick_sim_t *sim);
void tr_client_skies_process_tile_color(tr_tick_sim_t *sim, tr_tick_color_t *c);

#endif
