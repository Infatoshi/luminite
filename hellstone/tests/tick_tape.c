#define _GNU_SOURCE 1
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>

#include <openssl/crypto.h>
#include <openssl/sha.h>

#include "terraria/tick_driver.h"
#include "terraria/tile_query.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_weather.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/player/player.h"
#include "terraria/player/melee_hit.h"
#include "terraria/item/item.h"
#include "terraria/tick_worldgen.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_profile.h"
#include "terraria/world/ambient_wind.h"
#include "terraria/world/update_world.h"
#include "terraria/world/time_events.h"

enum {
    TR_TICK_TAPE_OK = 0,
    TR_TICK_TAPE_FAIL = 1,
    TR_TICK_TAPE_CONFIG = 2,
    TR_TICK_TAPE_PATH = 4096,
    TR_TICK_TAPE_MAX_TICKS = 1048576 /* 12 day/night cycles of 86400 */
};

#define TR_TICK_TAPE_ARENA ((size_t)3 * 1024 * 1024 * 1024)

typedef struct {
    char tape_dir[TR_TICK_TAPE_PATH];
    char dump_dir[TR_TICK_TAPE_PATH];
    int32_t ticks;
    int32_t dump_tick;
    int have_ticks;
    int bench;
    int workers;
    char render_dir[TR_TICK_TAPE_PATH];
    int32_t render_ticks[8];
    int render_nticks;
    int scene_cache_off;
    int waterfall_lights;
    int client_skies;
    int draw_dust_kill;
    int draw_writes;
    int draw_writes_set;
    double budget_s;
    /* snapshot_dir = <abs dir>, snapshot_every = K: at every K-th tick the
     * port's full state goes to <dir>/tick-N (checkpoint + sim.bin +
     * snapshot.json); resume = <abs snapshot tick dir> continues from it.
     * See the snapshot section below. */
    char snapshot_dir[TR_TICK_TAPE_PATH];
    int32_t snapshot_every;
    char resume_dir[TR_TICK_TAPE_PATH];
    /* statelog = <abs dir>: per-tick state log (tick_checkpoint.h). */
    char statelog_dir[TR_TICK_TAPE_PATH];
    /* keep_going = 1: a rand or digest mismatch is logged and the tape
     * continues; the exit status still fails. */
    int keep_going;
    /* Bulk gap probe (scripts/gap-probe.sh): probe = 1 runs a synthesized
     * tape (no oracle records) to its first UNIMPLEMENTED stop, without
     * rand/digest comparison. probe.npc / probe.item / probe.projectile /
     * probe.buff = ID mutate the restored sim before tick 1: an NPC spawned
     * 160 px right of the player, the item in inventory slot 0 (selected), a
     * player-owned projectile at the player, the buff for 300 ticks. -1 none. */
    int probe;
    int32_t probe_npc, probe_item, probe_proj, probe_buff;
    /* probe.tile / probe.wall = ID: the tile placed (forced) 3 tiles right of
     * the player's centre on its feet row, or the wall 2 rows above that,
     * and a Solar Flare Pickaxe (2786) or Solar Flare Hamaxe (3522) in slot 0
     * for the tape to mine it. */
    int32_t probe_tile, probe_wall;
    /* probe.liquid: 0 water, 1 lava, 2 honey poured around the player;
     * probe.mount: SetMount type; probe.aim: aim every tick at the probe NPC
     * (1) or at the nearest hostile NPC (2); probe.weaken = N: before every
     * tick each active hostile NPC (not friendly, lifeMax > 5, takes damage,
     * not the Eternia Crystal 548) above N life is set to N, so event probes
     * kill their spawns and the waves advance; probe.weaken_from = T starts
     * that at tape tick T (a Martian Probe 399 must live to start its event). */
    int32_t probe_liquid, probe_mount, probe_aim, probe_weaken, probe_weaken_from;
    /* probe.kill = tick: strike the probe NPC with lethal player damage
     * through NPC.StrikeNPC (port-only) so death-event arms run with
     * playerInteraction set. */
    int32_t probe_kill;
    /* probe.hit = damage: strike the probe NPC with that (non-lethal) player
     * damage at tick 1 through NPC.StrikeNPC (port-only), so the living
     * VanillaHitEffect dust arms run. */
    int32_t probe_hit;
    /* probe.kinst = tick: strike the probe NPC with HitInfo.InstantKill set
     * (port-only), so instantKill-only VanillaHitEffect arms run. */
    int32_t probe_kinst;
    /* probe.pound = tick: KillTile(fail: true, effectOnly: true) on the
     * probe.tile at that tick and the next one (port-only), the hammer
     * path (SlopeTile/PoundTile, WorldGen.cs 59826/59855). */
    int32_t probe_pound;
    /* probe.rig = tick: ReplaceTile(target 21) on the probe.tile 467 with
     * frameX forced to 144 so IsChestRigged trips HitSwitch (port-only,
     * WorldGen.cs 45391-45397). */
    int32_t probe_rig;
    /* probe.screen = 1: follow the my-player camera every tick
     * (Main.screenPosition, port-only; dust/gore on-screen culls). */
    int32_t probe_screen;
    /* probe.drop_item: Item.NewItem of this type on the probe NPC (or the
     * player when there is none) after spawning it. */
    int32_t probe_drop_item;
    /* probe.convert: WorldGen.Convert(conversionType) around the player. */
    int32_t probe_convert;
    int32_t probe_seed;
    /* probe.eclipse = 1: port-only Main.eclipse (Main.cs 933; rolls at
     * dawn) so eclipse-gated AI arms (Mothron NPC.cs 29278) can run. */
    int32_t probe_eclipse;
    /* probe.gamemode: port-only Main.GameMode override (0-3). */
    int32_t probe_game_mode;
    /* probe.hardmode = 1: port-only WorldGen.hardMode with no mech boss
     * downed; 2 also sets downedMechBoss1 (port-only; the global
     * MechBossSpawnersDropRule needs a valued death in hard mode). */
    int32_t probe_hardmode;
    /* probe.hardcore = 1: set my player's difficulty to 2 (hardcore) before
     * the probe spawns (port-only; death arms like DropTombstoneTownNPC). */
    int32_t probe_hardcore;
    /* probe.weaken_town = 1: let probe.weaken also clamp friendly (town)
     * NPCs, so town-death arms get a kill (port-only). */
    int32_t probe_weaken_town;
    /* probe.npc2 = ID: a second probe NPC spawned 160 px left of the player
     * (port-only; AnyNPCs(type) arms need a companion NPC alive). */
    int32_t probe_npc2;
    /* probe.mech_queen = 1: spawn probe.npc (type 127) with ai[3] = 1 so its
     * own AI sets NPC.mechQueen on the first tick, and one type-139 Probe
     * with ai[3] = 1, mirroring the zenith spawn at NPC.cs 65182-65187
     * (port-only). */
    int32_t probe_mech_queen;
    int32_t probe_npc_ai3;
    /* probe.halloween / probe.xmas = 1: set Main.halloween / Main.xMas
     * before the run (port-only; seasonal drop-condition arms). */
    int32_t probe_halloween;
    int32_t probe_xmas;
    /* probe.difficulty = F: the DifficultySliderPower slider value (0..1);
     * probe.difficulty_unlocked = 0 turns GetIsUnlocked off (default on). */
    float probe_difficulty;
    int32_t probe_difficulty_unlocked;
    int32_t probe_tile_dy;
    int32_t probe_tile_clear;
    int32_t probe_gas_trap;
    int32_t probe_pets_bought;
    int32_t probe_big_mimic;
    int32_t probe_shake, probe_shake_ground, probe_night;
    /* probe.moon: port-only world time draw; 1 = blood moon night
     * (Main.bloodMoon, Main.cs 922), 2 = plain night. */
    int32_t probe_moon;
    /* probe.chest_name: port-only named chest entries — every Main.chest[n]
     * gets name "Probe" (no recording reaches the named cursor-text arms,
     * Player.cs:28631 / 25939). */
    int32_t probe_chest_name;
    /* probe.dresser = T: port-only dresser interaction — from tick T through
     * T+6 the input is forced to a right-click on the bottom row of the
     * dresser probe.tiles places at feet +(3..5, -2..-1) (no recording
     * reaches the clothes-window arm, Player.cs:26645 / Main.cs:37775). */
    int32_t probe_dresser;
    /* probe.golf = T: port-only golf tee placement — at tick T-1 a golf tee
     * (494) is laid 3 tiles right of the centre, one row above the feet, and
     * from tick T through T+11 the mouse sits on the tee with left-click
     * pulses, so the held golf ball (probe.item) runs the
     * TryPlacingAGolfBallNearANearbyTee arm (Player.cs:41038, no recording
     * holds a golf ball near a tee). */
    int32_t probe_golf;
    /* probe.orb = T: port-only orb smash — at tick T-1 lay a 2x2 shadow orb
     * (31) at +3..+4 columns, on the two rows above the feet, put a Pwnhammer
     * (367, tile 31 is a hammer tile) in slot 0 (selected), and from tick T
     * through T+11 left-click pulses on the orb (WorldGen.KillTile fail on
     * tile 31 reaches the KillTile_MakeTileDust dust and orb-smash drop
     * arms). */
    int32_t probe_orb;
    /* probe.cam = 1: port-only camera — at tick 0 Main.screenPosition is
     * centered on the player (the real client follows the player; a bare
     * probe session leaves the restored (0,0), so Dust.NewDust's screen
     * cull, Dust.cs:161-165, culls everything). */
    int32_t probe_cam;
    /* probe.drop = T: port-only throw press pulses from tick T (every other
     * tick; dropItemCheck throws on the first press tick after a release).
     * Pairs with probe.item and probe.projectile to reach
     * DropSelectedItem_InterruptActionsThatUseAnimations. */
    int32_t probe_drop;
    /* probe.mouse = type: port-only Main.mouseItem — a SetDefaults'd item of
     * this type (stack 1) is placed in the mouse slot before tick 1. Pairs
     * with probe.drop to reach the dropItemCheck mouse-item arms
     * (Player.cs:3556-3590) and the DropSelectedItem swap (3638). */
    int32_t probe_mouse;
    /* probe.fav = slot: port-only favorited flag on that inventory slot.
     * Pairs with probe.drop to reach the favorited GetItem arm in
     * DropSelectedItem (Player.cs:3609-3617). */
    int32_t probe_fav;
    /* probe.invui = 1: port-only Main.playerInventory = 1. With probe.mouse
     * and probe.drop the drop condition's mouse-right clause and the
     * DropSelectedItem mouse swap run (Player.cs:3591, 3638). */
    int32_t probe_invui;
    /* probe.ctrlinv = T: from tick T, force controlInv and releaseInventory
     * on the local player after ApplyAction (the tape has no inventory key),
     * so the first UpdateDead/Ghost tick after a death runs the ported
     * TryOpeningInGameOptionsBasedOnInput arms (Player.cs:14682-14694). */
    int32_t probe_ctrlinv;
    /* probe.place = T: port-only object placement — at T-1 the box feet
     * +(1..4, -4..-1) is cleared and the floor row feet +(1..4, 0) is made
     * dirt; from T through T+5 the input is a left-click pulse on feet
     * +(2, -1) with slot 0 selected (probe.item provides the object item,
     * probe.armor=3,2216 the Paint Sprayer for the auto-paint arm). */
    int32_t probe_place;
    /* probe.walk = T: from tick T hold controlRight (the tape has no
     * movement keys), so a walking-pace arm (velocity.x != 0 with
     * velocity.y == 0, e.g. the boots flame trail) gets real input. */
    int32_t probe_walk;
    /* probe.dash = N: port-only dash state — player.dash/dashType N with
     * dashDelay -1 (a dash already started, as KeyDoubleTap leaves it,
     * Player.cs:47294 callers; the tape has no double-tap), forced every
     * tick so DashMovement runs its dashDelay < 0 arm. */
    int32_t probe_dash;
    /* probe.sleep = 1: port-only sleeping state — isSleeping with a bed
     * offset (StartSleeping leaves sleepingIndex >= 0 and a nonzero
     * visualOffsetOfBedBase, PlayerSleepingHelper.cs 125-158) and the
     * matching fullRotation (SetIsSleepingAndAdjustPlayerRotation,
     * PlayerSleepingHelper.cs 52-58), forced every tick so the sleeping
     * arms of RotatedRelativePoint/MouthPosition run with no bed tile. */
    int32_t probe_sleep;
    /* probe.guide = type: port-only Main.guideItem.type override (0 = the
     * scenario checkpoint's identity) so Recipe.CollectGuideRecipes runs in
     * the FindRecipes callers (Recipe.cs:610). */
    int32_t probe_guide;
    /* probe.chest = N: port-only open portable chest, forced every tick so
     * HandleBeingInChestRange runs its projectile arms (Player.cs:24950):
     * 2 = chest -2 with a spawned Money Trough (525), 5 = chest -5 with a
     * spawned Void Lens (734), 6 = chest -2 tracking an inactive slot (the
     * close arm). */
    int32_t probe_chest;
    int32_t probe_chest_proj;
    /* probe.forbid = 1: port-only Forbidden armor set — setForbidden 1 with
     * the cooldown unlocked and a held right tap, so the KeyDoubleTap
     * setForbidden arm (MinionRestTargetAim + CommandForbiddenStorm,
     * Player.cs:47294-47298) fires every tick. */
    int32_t probe_forbid;
    /* probe.frozen = N: port-only frozen/webbed/stoned state forced every
     * tick (1 = frozen, 2 = webbed, 3 = stoned; no recording carries the
     * debuff), so the wing block's frozen arm (Player.cs:22321-22329) runs
     * with no oracle. */
    int32_t probe_frozen;
    /* probe.rocket = 1: port-only rocket boots — rocketBoots 1 with
     * rocketTime re-armed at rocketTimeMax (Player.cs:1936) every tick, so
     * the rocket-wing time arm (Player.cs:22340-22348) fires while the
     * player is airborne. Pair with probe.armor="3,492" (Demon Wings,
     * wingSlot 1 -> wingsLogic 1); a one-shot 3-tile lift makes
     * velocity.Y != 0 real (the tape spawns the player on the ground). */
    int32_t probe_rocket;
    int32_t probe_rocket_lifted;
    /* probe.shimmer = 1: port-only Shimmering debuff — AddBuff 353 every
     * tick (no recording carries the debuff; the arm itself DelBuffs it
     * when the player is airborne over non-solid tiles), so the
     * UpdateBuffs Shimmering arm (Player.cs:9613-9646) and the
     * shimmering gates (gravity Player.cs:20278, transparency
     * Player.cs:15522) run with no oracle. */
    int32_t probe_shimmer;
    /* probe.mouth = type: port-only food/drink use — SetDefaults the held
     * item with itemAnimation armed every tick, then the ItemCheck
     * food/drink particle emitters fire directly (Player.cs:35783-35789,
     * 36397, 36413; itemAnimation < 1 returns early). Pair with
     * probe.mount=52 (wolf) for the WolfMouthPosition arm
     * (DelegateMethods.cs:123-129, Mount.cs:1976). */
    int32_t probe_mouth;
    /* probe.mench = item type: port-only melee-enchant on-hit — SetDefaults
     * the held item (5094 Tentacle Spike or 795 Blood Butcherer), re-arm the
     * spawn flag every tick, and call ApplyNPCOnHitEffects directly against
     * the probe NPC (Player.cs:37031). probe.mench_ench = 1-8 sets
     * meleeEnchant directly (UpdateBuffs' weapon-imbue arm,
     * Player.cs:9834-9856, is not in every tape's phase list), so the
     * spawned javelin's StatusNPC enchant prefix runs
     * (Projectile.cs:9429-9457). */
    int32_t probe_mench;
    int32_t probe_mench_ench;
    /* probe.qbuff = 1: port-only QuickBuff hotkey (the film quickbuff
     * action never appears in existing strips; tick_in_world.c strip 0081)
     * — calls Player.QuickBuff directly every tick. Pair with probe.inv to
     * seed the buff item. probe.qbuff_mana = N forces inventory slot 0's
     * item.mana = N each tick so the QuickBuff CheckMana arm runs
     * (Player.cs:4085-4098; no vanilla non-summon item has mana > 0 and
     * buffType > 0). */
    int32_t probe_qbuff;
    int32_t probe_qbuff_mana;
    /* probe.hunger = 1: port-only hunger reset — re-adds the Peckish
     * debuff 332 and calls TryToResetHungerToNeutral directly (the food
     * use at Player.cs:42607-42616 item_consume.c:1169; UpdateHungerBuffs
     * clears the stage, Player.cs:9891-9915). */
    int32_t probe_hunger;
    /* probe.ejump = N: port-only extra jump N (ExtraJumpLoader order, 0 =
     * Flipper ... 9 = Cloud) forced Enabled + Available every tick, then
     * ProcessJumps / UpdateHorizontalSpeeds / JumpVisuals run directly (no
     * recording carries a santank mount jump; mount 46 only Enables, index
     * 3, mount.c:2215). Pair N=3 with the santank OnStarted dust+gore tail
     * (VanillaExtraJumps.cs:109-146). */
    int32_t probe_ejump;
    /* probe.equips = 1: port-only UpdateEquips/UpdateArmorSets phase calls
     * (no existing recording's phase list reaches the equips phases; the
     * probe is the caller, as with probe.chest). Pair with probe.armor —
     * e.g. "4,4987" (Volatile Gelatin, Player.cs:12113) or
     * "0,189;1,190;2,130" (Stardust set, NewProjectile 623
     * Player.cs:13754) — so ApplyEquipFunctional and the set-bonus arms
     * run every tick. */
    int32_t probe_equips;
    /* probe.inv = "type:stack@slot;..." (inventory slots SetDefaults'd),
     * probe.armor = "slot,type;..." (Player.armor), probe.buffs =
     * "type,time;..." (AddBuff): port-only loadout changes on an existing
     * scenario checkpoint (scripts/pf-fuzz.py --probe). */
    char probe_inv[1024], probe_armor[256], probe_buffs[256];
    /* probe.bank4 = "type:stack@slot;..." (Player.bank4.item, same shape as
     * probe.inv): port-only void-bag loadout for the locked-door key arm
     * (Player.cs 26541-26564). */
    char probe_bank4[256];
    /* probe.tiles = "type@dx,dy:frameX,frameY;...": raw active tiles
     * written at the player's feet tile plus (dx, dy), frames as given (a
     * multi-tile object laid out by hand, like the scenario "tile" key). */
    char probe_tiles[1024];
    /* probe.tileuse = "type@T": port-only tile right-click — the tile is
     * laid at feet +(3, -1) (chest-family types get the 2x2 at
     * +(3..4, -2..-1); door 10 a 1x3 locked column frames 594/612/630 at
     * +(3, -3..-1); launcher 212 the 3x3 at +(3..5, -3..-1)) the tick
     * before T, then from T through T+11 the mouse sits on its center and
     * the use-tile key pulses every other tick (TileInteractionsUse fires
     * on releaseUseTile, Player.cs:25992). */
    char probe_tileuse[64];
    /* player_update = full: do not pin the Player.Update abort (the
     * oracle's player_update = full tapes). */
    int full_update;
    /* rng_trace = 1 (needs statelog): every Main.rand call with its C#
     * source line site, to <statelog>/rng.zst. */
    int rng_trace;
    /* rng_trace_gen = 1 (needs statelog): every WorldGen.genRand call, to
     * <statelog>/rng-gen.zst, same columns (oracle strip patch 0082). */
    int rng_trace_gen;
    /* light_log = 0|1|2|3 (needs statelog): the 0083 client frame's light
     * map to <statelog>/light.zst, the oracle's LuminiteLightLog format
     * (strip 0089; 3 = 2 here, the port writes no light-src.zst). */
    int light_log;
    /* abort_pins = all: apply the aimed-tape pins (interact list null,
     * releaseUseItem true) on every abort tape. Oracle runs recorded with
     * strip patch 0078 (out/cs/statelog-dev/oracle.sh) pin all tapes; the
     * older idle e0 gold tapes did not. */
    int abort_pins_all;
    /* digest_check = K: at each digest tick, compare the incremental digest
     * inputs (retained collections pack, cached tile chunk digests) with a
     * full re-encode of the live state and name the first stale field, slot
     * or chunk (tr_tick_checkpoint_digest_check). K > 1 also stores and
     * checks every K ticks; those extra stores build the retained pack early,
     * which can hide a lost touch, so K = 1 is the faithful check. */
    int32_t digest_check;
    /* ck_poison = 1 (debug): before every tick after the first, overwrite
     * the typed-backed checkpoint values with sentinels (tr_tick_sim_poison).
     * Stores (digest ticks, the state log) rewrite them first, so correct
     * code is unaffected; code that reads entity or world state from the
     * checkpoint objects instead of the typed fields reads garbage and the
     * replay diverges. Works with the state log on, which names the first
     * diverging field. */
    int ck_poison;
    /* draw_trace = 1: record Main.rand and WorldGen.genRand calls without
     * the state log, so a rand_draws failure lists the failing tick's calls
     * (main_draw, gen_draw lines) with their sites. */
    int draw_trace;
    /* statelog_threads = N: state log encoder threads; the log is the same
     * for any N. Default (0, auto): 2 under slot.sh (LUMINITE_SLOT set by
     * tape-replay.sh) or in a --batch/--serve child (LUMINITE_BATCH set by
     * main): a sweep or batch replay runs many at once. Else min(16, free
     * cores = online CPUs minus the 1-minute load average), at least 1. A
     * fixed 16 per replay put the 4-GPU box at load 143 with 37 replays. */
    int statelog_threads;
    /* statelog_from = T: the state log starts at tick T (a full snapshot),
     * not at the restore; ticks before T run without store, prepare or
     * capture. For a window before a known divergence. */
    int32_t statelog_from;
    /* snap_every = K (in a --serve request child): fork a frozen COW child
     * every K ticks; on a failure the replay hands the newest one to pass 2
     * with tick_tape --resume, so the 0..F prefix is not simulated twice. */
    int32_t snap_every;
    /* dbg_fail_draw = T (scratch, lane-check resume validation only): one
     * extra main_rand draw at tick T, so pass 1 FAILs rand_draws mid-run
     * with a frozen snapshot behind it. */
    int32_t dbg_fail_draw;
    /* statelog_state = 0: the statelog directory gets only the rng and
     * light logs (no state capture, no store or prepare per tick). */
    int statelog_state;
    /* statelog_base = 1 (with --serve): the server captures the restored
     * state once into SOCKET.base; a request's state log is then a delta
     * against it (DIR/base.txt names the base), so a window costs only the
     * changes since the restore, not a full snapshot. */
    int statelog_base;
    /* client_ded_world = 1 (debug, 0083 runs only): run the client frame as
     * a client but the world update with Main.dedServ true, so the frame can
     * be checked while the dedServ-false paths of other lanes are missing. */
    int client_ded_world;
    /* server_cosmetics = 0 or 1 (debug): override the oracle-0123 abort
     * default (1 for abort tapes, 0 for full) to replay a tape recorded
     * before strip 0123. */
    int server_cosmetics_set;
    int server_cosmetics;
} tape_cfg;

typedef struct {
    int32_t tick;
    char digest[65];
    int64_t rand_draws;
    char rand_state[17];
} tape_rec;

typedef struct {
    int32_t ticks;
    int32_t digest_every;
    /* Oracle strip 0099 arena options (tape.json "arena"; 0 when absent). */
    int32_t arena, arena_fence, arena_battle, arena_tile_updates_off, arena_spawns_off;
    int32_t arena_liquid_off; /* arena.liquid = 0 */
    int32_t arena_fence_x; /* arena.fence_x: the fence centre tile (0 = spawn) */
    /* Oracle strip 0103: tape.json main_rand_seed (has_seed 0 when absent). */
    int has_seed;
    int32_t main_rand_seed;
    int32_t checkpoint_every;
    /* Oracle strip 0119: tape.json "film_double_tap": 1. */
    int film_double_tap;
    /* Oracle strip 0125: tape.json "draw_writes": 1 (full tapes recorded
     * with the client frame's draw-time writes). */
    int draw_writes;
    /* Oracle strip 0131: tape.json "server_particles": 1 (abort tapes whose
     * SpawnParticlesDirect spawns nothing, as on a dedicated server). */
    int server_particles;
    char input[TR_TICK_TAPE_PATH];
    char action_tape[TR_TICK_TAPE_PATH];
    int32_t n_rec;
    tape_rec *recs;
} tape_meta;

static void cfg_init(tape_cfg *c)
{
    memset(c, 0, sizeof(*c));
    c->probe_npc = c->probe_item = c->probe_proj = c->probe_buff = c->probe_tile = c->probe_wall = -1;
    c->probe_liquid = c->probe_mount = c->probe_drop_item = c->probe_convert = -1;
    c->probe_kill = -1;
    c->probe_hit = -1;
    c->probe_kinst = -1;
    c->probe_pound = -1;
    c->probe_rig = -1;
    c->probe_seed = 0;
    c->probe_eclipse = 0;
    c->probe_hardcore = 0;
    c->probe_weaken_town = 0;
    c->probe_npc2 = -1;
    c->probe_mech_queen = 0;
    c->probe_halloween = 0;
    c->probe_xmas = 0;
    c->probe_game_mode = -1;
    c->probe_hardmode = 0;
    c->probe_difficulty = -1.0f;
    c->probe_difficulty_unlocked = 1;
    c->probe_tile_dy = 0;
    c->probe_tile_clear = 0;
    c->probe_gas_trap = 0;
    c->probe_pets_bought = 0;
    c->probe_big_mimic = 0;
    c->probe_shake = 0;
    c->probe_shake_ground = 2;
    c->probe_night = 0;
    c->probe_moon = 0;
    c->probe_chest_name = 0;
    c->probe_dresser = 0;
    c->probe_golf = 0;
    c->probe_orb = 0;
    c->probe_cam = 0;
    c->probe_drop = -1;
    c->probe_mouse = -1;
    c->probe_fav = -1;
    c->probe_invui = 0;
    c->probe_ctrlinv = -1;
    c->probe_walk = -1;
    c->probe_dash = -1;
    c->probe_sleep = 0;
    c->probe_guide = -1;
    c->probe_chest = 0;
    c->probe_forbid = 0;
    c->probe_frozen = 0;
    c->probe_rocket = 0;
    c->probe_rocket_lifted = 0;
    c->probe_shimmer = 0;
    c->probe_mouth = -1;
    c->probe_mench = -1;
    c->probe_mench_ench = 0;
    c->probe_qbuff = 0;
    c->probe_qbuff_mana = 0;
    c->probe_hunger = 0;
    c->probe_ejump = -1;
    c->probe_equips = 0;
    c->probe_chest_proj = -1;
    c->probe_place = -1;
    c->probe_aim = 0;
    c->probe_screen = 0;
    c->statelog_state = 1;
    c->statelog_threads = 0;
    /* Strip 0107 is live (installed 2026-10-09 21:53). */
    c->client_skies = 1;
    /* Strip 0109 is live and every full-mode run re-recorded on it
     * (DRIVE109DONE 2026-10-09 22:49). */
    c->waterfall_lights = 1;
}

/* bench = 2: user-space instructions retired by the tick loop, a
 * load-independent cost. -1 when perf events are unavailable. */
/* _POSIX_C_SOURCE hides the glibc prototype. */
extern long syscall(long number, ...);

static int insn_counter_open(unsigned long long config)
{
    struct perf_event_attr pe;
    memset(&pe, 0, sizeof(pe));
    pe.type = PERF_TYPE_HARDWARE;
    pe.size = sizeof(pe);
    pe.config = config;
    pe.disabled = 1;
    pe.exclude_kernel = 1;
    pe.exclude_hv = 1;
    return (int)syscall(SYS_perf_event_open, &pe, 0, -1, -1, 0);
}

static long long insn_counter_read(int fd)
{
    long long v = -1;
    if (fd < 0 || read(fd, &v, sizeof(v)) != (ssize_t)sizeof(v))
        return -1;
    return v;
}

/* TICK_TAPE_PERF_CTL=<fifo>: send perf record --control "enable" and
 * "disable" around the tick loop so a profile holds only simulation. */
static void perf_ctl(const char *cmd)
{
    const char *path = getenv("TICK_TAPE_PERF_CTL");
    FILE *f;
    if (!path || !path[0])
        return;
    f = fopen(path, "w");
    if (!f)
        return;
    fputs(cmd, f);
    fclose(f);
}

/* render = <dir>. A fixed palette for common tile types, a hash for the
 * rest; walls darken, liquids tint, air above the surface is sky. */
enum { RENDER_W = 240, RENDER_H = 135, RENDER_SCALE = 4 };

static void tile_rgb(const tr_world_t *w, int32_t x, int32_t y, double surface,
                     uint8_t rgb[3])
{
    static const struct { uint16_t t; uint8_t r, g, b; } pal[] = {
        {0, 151, 107, 75}, {1, 128, 128, 128}, {2, 28, 216, 94},
        {3, 27, 197, 109}, {5, 151, 107, 75}, {6, 140, 101, 80},
        {7, 150, 67, 22}, {8, 185, 164, 23}, {9, 185, 194, 195},
        {19, 191, 142, 111}, {22, 98, 95, 167}, {23, 141, 137, 223},
        {25, 109, 90, 128}, {30, 170, 120, 84}, {37, 104, 86, 84},
        {40, 146, 81, 68}, {53, 186, 168, 84}, {57, 68, 68, 76},
        {59, 92, 68, 73}, {60, 143, 215, 29}, {70, 93, 127, 255},
        {147, 211, 236, 241}, {161, 144, 195, 232}, {189, 223, 255, 255},
        {196, 144, 195, 232}, {199, 238, 85, 70}, {203, 181, 62, 59},
        {224, 102, 83, 90}, {396, 185, 146, 100}, {397, 214, 184, 138}
    };
    size_t id;
    size_t k;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) {
        rgb[0] = rgb[1] = rgb[2] = 0;
        return;
    }
    id = tr_tile_id(w, x, y);
    if (w->state[id].bits & TR_STATE_ACTIVE) {
        uint16_t t = w->tile_type[id];
        uint32_t h = (uint32_t)t * 2654435761u;
        for (k = 0; k < sizeof(pal) / sizeof(pal[0]); k++) {
            if (pal[k].t == t) {
                rgb[0] = pal[k].r;
                rgb[1] = pal[k].g;
                rgb[2] = pal[k].b;
                return;
            }
        }
        rgb[0] = (uint8_t)(80 + (h >> 8) % 160);
        rgb[1] = (uint8_t)(80 + (h >> 16) % 160);
        rgb[2] = (uint8_t)(80 + (h >> 24) % 160);
        return;
    }
    if (w->liquid && w->liquid[id].amount > 0) {
        uint8_t lt = (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
        uint8_t a = w->liquid[id].amount;
        if (lt == 1) { rgb[0] = 253; rgb[1] = (uint8_t)(32 + a / 8); rgb[2] = 3; }
        else if (lt == 2) { rgb[0] = 254; rgb[1] = 194; rgb[2] = 20; }
        else if (lt == 3) { rgb[0] = 218; rgb[1] = 167; rgb[2] = 255; }
        else { rgb[0] = 9; rgb[1] = (uint8_t)(61 + a / 8); rgb[2] = 191; }
        return;
    }
    if (w->wall_type[id] != 0) {
        uint32_t h = (uint32_t)w->wall_type[id] * 2246822519u;
        rgb[0] = (uint8_t)(40 + (h >> 8) % 50);
        rgb[1] = (uint8_t)(34 + (h >> 16) % 45);
        rgb[2] = (uint8_t)(30 + (h >> 24) % 40);
        return;
    }
    if ((double)y < surface) {
        rgb[0] = 132; rgb[1] = 170; rgb[2] = 248;
    } else {
        rgb[0] = 22; rgb[1] = 18; rgb[2] = 16;
    }
}

static uint8_t *render_window(const tr_world_t *w, int32_t x0, int32_t y0,
                              double surface)
{
    size_t n = (size_t)RENDER_W * RENDER_H * 3;
    uint8_t *buf = (uint8_t *)malloc(n);
    int32_t i;
    int32_t j;
    if (!buf || !w->tile_type || !w->state || !w->wall_type) {
        free(buf);
        return NULL;
    }
    for (j = 0; j < RENDER_H; j++)
        for (i = 0; i < RENDER_W; i++)
            tile_rgb(w, x0 + i, y0 + j, surface,
                     buf + ((size_t)j * RENDER_W + (size_t)i) * 3);
    return buf;
}

static void player_tile(const tr_tick_sim_t *sim, int32_t *tx, int32_t *ty)
{
    *tx = 0;
    *ty = 0;
    if (sim->player_count > 0) {
        *tx = (int32_t)(sim->players[0].position.x / 16.0f);
        *ty = (int32_t)(sim->players[0].position.y / 16.0f);
    }
}

static int write_ppm(const char *dir, const char *name, const uint8_t *buf,
                     int32_t mark_x, int32_t mark_y)
{
    char path[TR_TICK_TAPE_PATH];
    FILE *f;
    int32_t y;
    int32_t x;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    f = fopen(path, "wb");
    if (!f)
        return -1;
    fprintf(f, "P6\n%d %d\n255\n", RENDER_W * RENDER_SCALE,
            RENDER_H * RENDER_SCALE);
    for (y = 0; y < RENDER_H * RENDER_SCALE; y++) {
        for (x = 0; x < RENDER_W * RENDER_SCALE; x++) {
            int32_t tx = x / RENDER_SCALE;
            int32_t ty = y / RENDER_SCALE;
            uint8_t px[3];
            memcpy(px, buf + ((size_t)ty * RENDER_W + (size_t)tx) * 3, 3);
            /* Player 0: a 2x3-tile outline. */
            if (tx >= mark_x && tx < mark_x + 2 && ty >= mark_y
                && ty < mark_y + 3
                && (x % RENDER_SCALE == 0 || y % RENDER_SCALE == 0)) {
                px[0] = 255; px[1] = 40; px[2] = 200;
            }
            fwrite(px, 1, 3, f);
        }
    }
    return fclose(f) == 0 ? 0 : -1;
}

/* Worker processes (workers = K) report their sim ticks/s here: a
 * positive rate on PASS, -1 on failure. */
static int g_worker_fd = -1;
static double g_loop_t0;
static double g_loop_end_s;
static double g_loop_t1;

/* rate, loop start, end of the last tick's simulation (CLOCK_MONOTONIC). */
static void worker_report(double rate)
{
    if (g_worker_fd >= 0) {
        double rec[3];
        ssize_t n;
        rec[0] = rate;
        rec[1] = g_loop_t0;
        rec[2] = g_loop_t1;
        n = write(g_worker_fd, rec, sizeof(rec));
        (void)n;
        close(g_worker_fd);
        g_worker_fd = -1;
    }
}

static int fail_cfg(FILE *err, const char *msg, const char *detail)
{
    if (detail)
        fprintf(err, "config error: %s: %s\n", msg, detail);
    else
        fprintf(err, "config error: %s\n", msg);
    return TR_TICK_TAPE_CONFIG;
}

static int set_key(tape_cfg *c, const char *key, const char *value, FILE *err)
{
    if (strcmp(key, "probe.inv") == 0 || strcmp(key, "probe.armor") == 0
        || strcmp(key, "probe.buffs") == 0 || strcmp(key, "probe.tiles") == 0
        || strcmp(key, "probe.bank4") == 0
        || strcmp(key, "probe.tileuse") == 0) {
        char *dst = strcmp(key, "probe.inv") == 0 ? c->probe_inv
            : strcmp(key, "probe.armor") == 0 ? c->probe_armor
            : strcmp(key, "probe.tiles") == 0 ? c->probe_tiles
            : strcmp(key, "probe.bank4") == 0 ? c->probe_bank4
            : strcmp(key, "probe.tileuse") == 0 ? c->probe_tileuse : c->probe_buffs;
        size_t cap = strcmp(key, "probe.inv") == 0 ? sizeof(c->probe_inv)
            : strcmp(key, "probe.armor") == 0 ? sizeof(c->probe_armor)
            : strcmp(key, "probe.tiles") == 0 ? sizeof(c->probe_tiles)
            : strcmp(key, "probe.bank4") == 0 ? sizeof(c->probe_bank4)
            : strcmp(key, "probe.tileuse") == 0 ? sizeof(c->probe_tileuse)
            : sizeof(c->probe_buffs);
        if (strlen(value) >= cap)
            return fail_cfg(err, "probe list too long", key);
        memcpy(dst, value, strlen(value) + 1);
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "probe") == 0 || strncmp(key, "probe.", 6) == 0) {
        char *end = NULL;
        if (strcmp(key, "probe.difficulty") == 0) {
            float f = strtof(value, &end);
            if (!end || *end != 0)
                return fail_cfg(err, "probe.difficulty takes a float", value);
            c->probe_difficulty = f;
            return TR_TICK_TAPE_OK;
        }
        long v = strtol(value, &end, 10);
        if (!end || *end != 0)
            return fail_cfg(err, "probe keys take an integer", value);
        if (strcmp(key, "probe") == 0) c->probe = v != 0;
        else if (strcmp(key, "probe.npc") == 0) c->probe_npc = (int32_t)v;
        else if (strcmp(key, "probe.item") == 0) c->probe_item = (int32_t)v;
        else if (strcmp(key, "probe.projectile") == 0) c->probe_proj = (int32_t)v;
        else if (strcmp(key, "probe.buff") == 0) c->probe_buff = (int32_t)v;
        else if (strcmp(key, "probe.tile") == 0) c->probe_tile = (int32_t)v;
        else if (strcmp(key, "probe.wall") == 0) c->probe_wall = (int32_t)v;
        else if (strcmp(key, "probe.liquid") == 0) c->probe_liquid = (int32_t)v;
        else if (strcmp(key, "probe.mount") == 0) c->probe_mount = (int32_t)v;
        else if (strcmp(key, "probe.aim") == 0) c->probe_aim = (int32_t)v;
        else if (strcmp(key, "probe.screen") == 0) c->probe_screen = (int32_t)v;
        else if (strcmp(key, "probe.weaken") == 0) c->probe_weaken = (int32_t)v;
        else if (strcmp(key, "probe.weaken_from") == 0) c->probe_weaken_from = (int32_t)v;
        else if (strcmp(key, "probe.drop_item") == 0) c->probe_drop_item = (int32_t)v;
        else if (strcmp(key, "probe.kill") == 0) c->probe_kill = (int32_t)v;
        else if (strcmp(key, "probe.kinst") == 0) c->probe_kinst = (int32_t)v;
        else if (strcmp(key, "probe.hit") == 0) c->probe_hit = (int32_t)v;
        else if (strcmp(key, "probe.pound") == 0) c->probe_pound = (int32_t)v;
        else if (strcmp(key, "probe.rig") == 0) c->probe_rig = (int32_t)v;
        else if (strcmp(key, "probe.convert") == 0) c->probe_convert = (int32_t)v;
        /* probe.seed: 1 tenthAnniversaryWorld, 2 getGoodWorld, 4 zenithWorld,
         * 8 drunkWorld, 16 remixWorld, set before the probe spawns (port-only
         * secret-seed probes). */
        else if (strcmp(key, "probe.seed") == 0) c->probe_seed = (int32_t)v;
        else if (strcmp(key, "probe.hardcore") == 0) c->probe_hardcore = (int32_t)v;
        else if (strcmp(key, "probe.weaken_town") == 0) c->probe_weaken_town = (int32_t)v;
        else if (strcmp(key, "probe.npc2") == 0) c->probe_npc2 = (int32_t)v;
        else if (strcmp(key, "probe.mech_queen") == 0) c->probe_mech_queen = (int32_t)v;
        /* probe.npc_ai3=N: spawn probe.npc with ai[3] = N (e.g. 1 = Empress
         * phase 2, AI_120_HallowBoss_IsInPhase2 NPC.cs 33941-33947). */
        else if (strcmp(key, "probe.npc_ai3") == 0) c->probe_npc_ai3 = (int32_t)v;
        else if (strcmp(key, "probe.halloween") == 0) c->probe_halloween = (int32_t)v;
        else if (strcmp(key, "probe.xmas") == 0) c->probe_xmas = (int32_t)v;
        else if (strcmp(key, "probe.eclipse") == 0) c->probe_eclipse = (int32_t)v;
        /* probe.gamemode: Main.GameMode override (0-3, 3 = journey). */
        else if (strcmp(key, "probe.gamemode") == 0) c->probe_game_mode = (int32_t)v;
        /* probe.hardmode: WorldGen.hardMode override (1 = no mech downed,
         * 2 = mech1 downed). */
        else if (strcmp(key, "probe.hardmode") == 0) c->probe_hardmode = (int32_t)v;
        /* probe.difficulty_unlocked: DifficultySliderPower.GetIsUnlocked. */
        else if (strcmp(key, "probe.difficulty_unlocked") == 0) c->probe_difficulty_unlocked = (int32_t)v;
        /* probe.tile_dy: rows to add to probe.tile's target (negative is up). */
        else if (strcmp(key, "probe.tile_dy") == 0) c->probe_tile_dy = (int32_t)v;
        /* probe.tile_clear=N: deactivate the 2-wide, N-high box ending at
         * probe.tile's target before PlaceTile (no framing, no drops). */
        else if (strcmp(key, "probe.tile_clear") == 0) c->probe_tile_clear = (int32_t)v;
        /* probe.gas_trap=N: Gas Traps (5346) x N in slot 0 of the first
         * chest, then Projectile.GasTrapCheck on that chest. */
        else if (strcmp(key, "probe.gas_trap") == 0) c->probe_gas_trap = (int32_t)v;
        /* probe.pets_bought=1: NPC.boughtCat/Dog/Bunny set before the probe. */
        else if (strcmp(key, "probe.pets_bought") == 0) c->probe_pets_bought = (int32_t)v;
        /* probe.big_mimic=KEY: hardmode on, the first chest emptied but for
         * one KEY (3091 Night, 3092 Light), then NPC.BigMimicSummonCheck. */
        else if (strcmp(key, "probe.big_mimic") == 0) c->probe_big_mimic = (int32_t)v;
        /* probe.shake=N: shake the first qualifying tree on probe.shake_ground
         * (tile type, default 2 grass) N times (WorldGen.ShakeTree), then
         * list the NPC and item types present. probe.night=1 sets
         * Main.dayTime false first. */
        else if (strcmp(key, "probe.shake") == 0) c->probe_shake = (int32_t)v;
        else if (strcmp(key, "probe.shake_ground") == 0) c->probe_shake_ground = (int32_t)v;
        else if (strcmp(key, "probe.night") == 0) c->probe_night = (int32_t)v;
        else if (strcmp(key, "probe.moon") == 0) c->probe_moon = (int32_t)v;
        else if (strcmp(key, "probe.chest_name") == 0) c->probe_chest_name = (int32_t)v;
        else if (strcmp(key, "probe.dresser") == 0) c->probe_dresser = (int32_t)v;
        else if (strcmp(key, "probe.golf") == 0) c->probe_golf = (int32_t)v;
        else if (strcmp(key, "probe.orb") == 0) c->probe_orb = (int32_t)v;
        else if (strcmp(key, "probe.cam") == 0) c->probe_cam = (int32_t)v;
        else if (strcmp(key, "probe.drop") == 0) c->probe_drop = (int32_t)v;
        else if (strcmp(key, "probe.mouse") == 0) c->probe_mouse = (int32_t)v;
        else if (strcmp(key, "probe.fav") == 0) c->probe_fav = (int32_t)v;
        else if (strcmp(key, "probe.invui") == 0) c->probe_invui = (int32_t)v;
        else if (strcmp(key, "probe.ctrlinv") == 0) c->probe_ctrlinv = (int32_t)v;
        else if (strcmp(key, "probe.place") == 0) c->probe_place = (int32_t)v;
        else if (strcmp(key, "probe.walk") == 0) c->probe_walk = (int32_t)v;
        else if (strcmp(key, "probe.dash") == 0) c->probe_dash = (int32_t)v;
        else if (strcmp(key, "probe.sleep") == 0) c->probe_sleep = (int32_t)v;
        else if (strcmp(key, "probe.guide") == 0) c->probe_guide = (int32_t)v;
        else if (strcmp(key, "probe.chest") == 0) c->probe_chest = (int32_t)v;
        else if (strcmp(key, "probe.forbid") == 0) c->probe_forbid = (int32_t)v;
        else if (strcmp(key, "probe.frozen") == 0) c->probe_frozen = (int32_t)v;
        else if (strcmp(key, "probe.rocket") == 0) c->probe_rocket = (int32_t)v;
        else if (strcmp(key, "probe.shimmer") == 0) c->probe_shimmer = (int32_t)v;
        else if (strcmp(key, "probe.mouth") == 0) c->probe_mouth = (int32_t)v;
        else if (strcmp(key, "probe.mench") == 0) c->probe_mench = (int32_t)v;
        else if (strcmp(key, "probe.mench_ench") == 0) c->probe_mench_ench = (int32_t)v;
        else if (strcmp(key, "probe.qbuff") == 0) c->probe_qbuff = (int32_t)v;
        else if (strcmp(key, "probe.qbuff_mana") == 0) c->probe_qbuff_mana = (int32_t)v;
        else if (strcmp(key, "probe.hunger") == 0) c->probe_hunger = (int32_t)v;
        else if (strcmp(key, "probe.ejump") == 0) c->probe_ejump = (int32_t)v;
        else if (strcmp(key, "probe.equips") == 0) c->probe_equips = (int32_t)v;
        else return fail_cfg(err, "unknown probe key", key);
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "tape") == 0) {
        /* Repo confs name tapes as out/... under the repo root. */
        char rooted[sizeof(c->tape_dir)];
        if (strncmp(value, "out/", 4) == 0) {
            int n = snprintf(rooted, sizeof(rooted), "%s/%s", LUMINITE_ROOT, value);
            if (n < 0 || (size_t)n >= sizeof(rooted))
                return fail_cfg(err, "tape too long", value);
            value = rooted;
        }
        if (value[0] != '/')
            return fail_cfg(err, "tape must be absolute", value);
        if (strlen(value) >= sizeof(c->tape_dir))
            return fail_cfg(err, "tape too long", value);
        memcpy(c->tape_dir, value, strlen(value) + 1);
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "ticks") == 0) {
        char *end = NULL;
        long v;
        if (value[0] == 0)
            return TR_TICK_TAPE_OK;
        v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 1)
            return fail_cfg(err, "ticks must be a positive integer", value);
        if (v > TR_TICK_TAPE_MAX_TICKS)
            return fail_cfg(err, "ticks too large", value);
        c->ticks = (int32_t)v;
        c->have_ticks = 1;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "statelog") == 0) {
        if (value[0] != '/')
            return fail_cfg(err, "statelog must be absolute", value);
        if (strlen(value) >= sizeof(c->statelog_dir))
            return fail_cfg(err, "statelog too long", value);
        memcpy(c->statelog_dir, value, strlen(value) + 1);
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "light_log") == 0) {
        if (value[0] < '0' || value[0] > '3' || value[1] != 0)
            return fail_cfg(err, "light_log must be 0, 1, 2 or 3", value);
        c->light_log = value[0] - '0';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "rng_trace_gen") == 0) {
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "rng_trace_gen must be 0 or 1", value);
        c->rng_trace_gen = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "rng_trace") == 0) {
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "rng_trace must be 0 or 1", value);
        c->rng_trace = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "statelog_base") == 0) {
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "statelog_base must be 0 or 1", value);
        c->statelog_base = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "statelog_state") == 0) {
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "statelog_state must be 0 or 1", value);
        c->statelog_state = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "statelog_from") == 0) {
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 0 || v > INT32_MAX)
            return fail_cfg(err, "statelog_from must be a tick >= 0", value);
        c->statelog_from = (int32_t)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "snap_every") == 0) {
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 0 || v > INT32_MAX)
            return fail_cfg(err, "snap_every must be a tick count >= 0", value);
        c->snap_every = (int32_t)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "dbg_fail_draw") == 0) {
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 0 || v > INT32_MAX)
            return fail_cfg(err, "dbg_fail_draw must be a tick >= 0", value);
        c->dbg_fail_draw = (int32_t)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "statelog_threads") == 0) {
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 1 || v > 256)
            return fail_cfg(err, "statelog_threads must be 1..256", value);
        c->statelog_threads = (int)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "draw_trace") == 0) {
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "draw_trace must be 0 or 1", value);
        c->draw_trace = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "ck_poison") == 0) {
        /* 1 = everything, else a TR_CK_POISON_* mask (tick_sim.h). */
        c->ck_poison = atoi(value);
        if (c->ck_poison == 1)
            c->ck_poison = TR_CK_POISON_ALL;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "digest_check") == 0) {
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 0 || v > 100000000)
            return fail_cfg(err, "digest_check must be 0 or a positive tick count", value);
        c->digest_check = (int32_t)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "abort_pins") == 0) {
        if (strcmp(value, "aimed") != 0 && strcmp(value, "all") != 0)
            return fail_cfg(err, "abort_pins must be aimed or all", value);
        c->abort_pins_all = strcmp(value, "all") == 0;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "server_cosmetics") == 0) {
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "server_cosmetics must be 0 or 1", value);
        c->server_cosmetics_set = 1;
        c->server_cosmetics = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "client_ded_world") == 0) {
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "client_ded_world must be 0 or 1", value);
        c->client_ded_world = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "keep_going") == 0) {
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "keep_going must be 0 or 1", value);
        c->keep_going = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "player_update") == 0) {
        if (strcmp(value, "abort") != 0 && strcmp(value, "full") != 0)
            return fail_cfg(err, "player_update must be abort or full", value);
        c->full_update = strcmp(value, "full") == 0;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "dump_tick") == 0) {
        char *end = NULL;
        long v;
        if (value[0] == 0)
            return TR_TICK_TAPE_OK;
        v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 1)
            return fail_cfg(err, "dump_tick must be a positive integer", value);
        c->dump_tick = (int32_t)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "bench") == 0) {
        /* bench = 1: check RNG draws and state every tick but the full
         * state digest only on the last tick; report simulation-only
         * ticks per second. bench = 2 skips that digest too, for
         * profilers only: its result is not a parity check. */
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0
            && strcmp(value, "2") != 0)
            return fail_cfg(err, "bench must be 0, 1 or 2", value);
        c->bench = value[0] - '0';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "workers") == 0) {
        /* workers = K (bench only): load once, fork K copy-on-write
         * replays, report their summed and wall-clock throughput. */
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 1 || v > 256)
            return fail_cfg(err, "workers must be 1..256", value);
        c->workers = (int)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "render") == 0) {
        /* render = <abs dir>: PPM tile maps around player 0 at tick 0 and
         * at the end, plus the oracle's final checkpoint over the same
         * window. */
        if (value[0] != '/')
            return fail_cfg(err, "render must be absolute", value);
        if (strlen(value) >= sizeof(c->render_dir))
            return fail_cfg(err, "render too long", value);
        memcpy(c->render_dir, value, strlen(value) + 1);
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "render_tick") == 0) {
        /* render_tick = N (repeatable, up to 8): also draw the native
         * window at tick N. */
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 1 || c->render_nticks >= 8)
            return fail_cfg(err, "render_tick must be a positive tick, at most 8", value);
        c->render_ticks[c->render_nticks++] = (int32_t)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "client_skies") == 0) {
        /* client_skies = 1: the client frame's real skies (strip 0107,
         * src/tick/client_skies.c). Default 1 since 0107 is live. */
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "client_skies must be 0 or 1", value);
        c->client_skies = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "draw_writes") == 0) {
        /* draw_writes = 1: all of strip 0125's draw-time writes in the
         * client frame: DrawNPCs spike-ball rotation, SortDrawCacheWorms,
         * DrawProj itemRotation (sim->draw_writes_0125) and the DrawDust
         * kill (draw_dust_kill). Default 0 until 0125 is live. */
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0 && strcmp(value, "2") != 0)
            return fail_cfg(err, "draw_writes must be 0, 1 or 2", value);
        c->draw_writes = value[0] - '0';
        c->draw_writes_set = 1;
        c->draw_dust_kill = c->draw_writes > 0;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "draw_dust_kill") == 0) {
        /* draw_dust_kill = 1: Main.DrawDust's deactivations in the client
         * frame (strip 0125). Default 0 until 0125 is live. */
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "draw_dust_kill must be 0 or 1", value);
        c->draw_dust_kill = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "waterfall_lights") == 0) {
        /* waterfall_lights = 1: the client frame's waterfall walk and lights
         * (src/tick/waterfall.c). Default 1 since oracle strip 0109. */
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "waterfall_lights must be 0 or 1", value);
        c->waterfall_lights = value[0] == '1';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "scene_cache") == 0) {
        /* scene_cache = 0: rescan SceneMetrics every tick (A/B check). */
        if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
            return fail_cfg(err, "scene_cache must be 0 or 1", value);
        c->scene_cache_off = value[0] == '0';
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "snapshot_dir") == 0 || strcmp(key, "resume") == 0) {
        char *dst = key[0] == 's' ? c->snapshot_dir : c->resume_dir;
        if (value[0] != '/')
            return fail_cfg(err, "snapshot_dir and resume must be absolute", value);
        if (strlen(value) >= sizeof(c->snapshot_dir))
            return fail_cfg(err, "path too long", value);
        memcpy(dst, value, strlen(value) + 1);
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "snapshot_every") == 0) {
        char *end = NULL;
        long v = strtol(value, &end, 10);
        if (!end || *end != 0 || v < 1)
            return fail_cfg(err, "snapshot_every must be a positive integer", value);
        c->snapshot_every = (int32_t)v;
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "dump_dir") == 0) {
        if (value[0] != '/')
            return fail_cfg(err, "dump_dir must be absolute", value);
        if (strlen(value) >= sizeof(c->dump_dir))
            return fail_cfg(err, "dump_dir too long", value);
        memcpy(c->dump_dir, value, strlen(value) + 1);
        return TR_TICK_TAPE_OK;
    }
    if (strcmp(key, "budget_s") == 0) {
        char *end = NULL;
        double v;
        if (value[0] == 0)
            return TR_TICK_TAPE_OK;
        v = strtod(value, &end);
        if (!end || *end != 0 || v <= 0.0)
            return fail_cfg(err, "budget_s must be a positive number", value);
        c->budget_s = v;
        return TR_TICK_TAPE_OK;
    }
    return fail_cfg(err, "unknown key", key);
}

static int load_conf(tape_cfg *c, const char *path, FILE *err)
{
    FILE *f;
    char line[8192];
    if (path[0] != '/')
        return fail_cfg(err, "path must be absolute", "--conf");
    f = fopen(path, "r");
    if (!f)
        return fail_cfg(err, "cannot open --conf", path);
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        char *eq;
        char *val;
        size_t n;
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == 0 || *p == '#' || *p == '\n')
            continue;
        eq = strchr(p, '=');
        if (!eq) {
            fclose(f);
            return fail_cfg(err, "conf line missing =", p);
        }
        *eq = 0;
        val = eq + 1;
        n = strlen(p);
        while (n > 0 && (p[n - 1] == ' ' || p[n - 1] == '\t'))
            p[--n] = 0;
        while (*val == ' ' || *val == '\t')
            val++;
        n = strlen(val);
        while (n > 0 && (val[n - 1] == '\n' || val[n - 1] == '\r'
                         || val[n - 1] == ' ' || val[n - 1] == '\t'))
            val[--n] = 0;
        if (n >= 2 && ((val[0] == '"' && val[n - 1] == '"')
                       || (val[0] == '\'' && val[n - 1] == '\''))) {
            val[n - 1] = 0;
            val++;
        }
        if (set_key(c, p, val, err) != TR_TICK_TAPE_OK) {
            fclose(f);
            return TR_TICK_TAPE_CONFIG;
        }
    }
    fclose(f);
    return TR_TICK_TAPE_OK;
}

static int parse_args(tape_cfg *c, int argc, char **argv, FILE *err)
{
    int i;
    int have_conf = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0) {
            if (i + 1 >= argc)
                return fail_cfg(err, "--conf needs PATH", NULL);
            if (have_conf)
                return fail_cfg(err, "duplicate --conf", NULL);
            have_conf = 1;
            if (load_conf(c, argv[++i], err) != TR_TICK_TAPE_OK)
                return TR_TICK_TAPE_CONFIG;
        } else if (strcmp(argv[i], "--set") == 0) {
            char *eq;
            if (i + 1 >= argc)
                return fail_cfg(err, "--set needs key=value", NULL);
            eq = strchr(argv[++i], '=');
            if (!eq)
                return fail_cfg(err, "--set needs key=value", argv[i]);
            *eq = 0;
            if (set_key(c, argv[i], eq + 1, err) != TR_TICK_TAPE_OK)
                return TR_TICK_TAPE_CONFIG;
        } else {
            return fail_cfg(err, "unknown argument", argv[i]);
        }
    }
    if (!have_conf)
        return fail_cfg(err, "--conf PATH is required", NULL);
    if (c->tape_dir[0] == 0)
        return fail_cfg(err, "tape is required", NULL);
    return TR_TICK_TAPE_OK;
}

/* 1 when a captured identity.json says "dedicated_server": false (oracle
 * strip 0083 full mode). */
static int identity_is_client(const char *json, size_t n)
{
    const char *k = "\"dedicated_server\"";
    const char *p;
    const char *end = json + n;
    for (p = json; p + strlen(k) <= end; p++) {
        if (memcmp(p, k, strlen(k)) != 0)
            continue;
        p += strlen(k);
        while (p < end && (*p == ' ' || *p == ':' || *p == '\t' || *p == '\n' || *p == '\r'))
            p++;
        return p + 5 <= end && memcmp(p, "false", 5) == 0;
    }
    return 0;
}

static int read_all(const char *path, char **out, size_t *n)
{
    FILE *f = fopen(path, "rb");
    long sz;
    char *buf;
    if (!f)
        return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return -1;
    }
    if ((size_t)sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    buf[sz] = 0;
    *out = buf;
    *n = (size_t)sz;
    return 0;
}

static int json_find_number_at(const char *json, const char *key, long *out)
{
    char pat[128];
    const char *p;
    char *end = NULL;
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    p = strstr(json, pat);
    if (!p)
        return -1;
    p += strlen(pat);
    while (*p == ' ')
        p++;
    if (strncmp(p, "null", 4) == 0) {
        *out = 0;
        return 1;
    }
    *out = strtol(p, &end, 10);
    if (!end || end == p)
        return -1;
    return 0;
}

static int json_find_string_at(const char *json, const char *key, char *dst,
                               size_t cap)
{
    char pat[128];
    const char *p;
    size_t i = 0;
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    p = strstr(json, pat);
    if (!p)
        return -1;
    p += strlen(pat);
    while (p[i] && p[i] != '"' && i + 1 < cap) {
        dst[i] = p[i];
        i++;
    }
    dst[i] = 0;
    return 0;
}

static int parse_tape_json(const char *path, tape_meta *m, FILE *err)
{
    char *json = NULL;
    size_t n = 0;
    long v;
    const char *recs;
    const char *p;
    memset(m, 0, sizeof(*m));
    if (read_all(path, &json, &n) != 0) {
        fprintf(err, "cannot read %s\n", path);
        return -1;
    }
    if (json_find_number_at(json, "ticks", &v) != 0 || v < 1) {
        fprintf(err, "tape.json missing ticks\n");
        free(json);
        return -1;
    }
    m->ticks = (int32_t)v;
    if (json_find_number_at(json, "digest_every", &v) != 0) {
        fprintf(err, "tape.json missing digest_every\n");
        free(json);
        return -1;
    }
    m->digest_every = (int32_t)v;
    {
        long av;
        m->arena = json_find_number_at(json, "arena", &av) == 0 ? (int32_t)av : 0;
        m->film_double_tap = json_find_number_at(json, "film_double_tap", &av) == 0 && av == 1;
        m->draw_writes = json_find_number_at(json, "draw_writes", &av) == 0 && av >= 1 && av <= 2 ? (int)av : 0;
        m->server_particles = json_find_number_at(json, "server_particles", &av) == 0 && av == 1;
        m->arena_fence = json_find_number_at(json, "arena_fence", &av) == 0 ? (int32_t)av : 0;
        m->arena_fence_x = json_find_number_at(json, "arena_fence_x", &av) == 0 ? (int32_t)av : 0;
        m->arena_battle = json_find_number_at(json, "arena_battle", &av) == 0 ? (int32_t)av : 0;
        m->arena_tile_updates_off = json_find_number_at(json, "arena_tile_updates", &av) == 0 && av == 0;
        /* Strip 0112: "arena_spawns": 0 only when set. */
        m->arena_spawns_off = json_find_number_at(json, "arena_spawns", &av) == 0 && av == 0;
        m->arena_liquid_off = json_find_number_at(json, "arena_liquid", &av) == 0 && av == 0;
        m->has_seed = json_find_number_at(json, "main_rand_seed", &av) == 0;
        m->main_rand_seed = m->has_seed ? (int32_t)av : 0;
    }
    if (json_find_number_at(json, "checkpoint_every", &v) != 0)
        m->checkpoint_every = 0;
    else
        m->checkpoint_every = (int32_t)v;
    if (json_find_string_at(json, "input", m->input, sizeof(m->input)) != 0) {
        fprintf(err, "tape.json missing input\n");
        free(json);
        return -1;
    }
    if (json_find_string_at(json, "tape", m->action_tape, sizeof(m->action_tape)) != 0)
        m->action_tape[0] = 0;
    recs = strstr(json, "\"records\":[");
    if (!recs) {
        fprintf(err, "tape.json missing records\n");
        free(json);
        return -1;
    }
    m->recs = (tape_rec *)calloc((size_t)m->ticks, sizeof(tape_rec));
    if (!m->recs) {
        free(json);
        return -1;
    }
    p = strchr(recs, '[');
    if (!p) {
        free(json);
        free(m->recs);
        return -1;
    }
    p++;
    while (*p) {
        tape_rec *r;
        const char *obj;
        long tick;
        long draws;
        while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t' || *p == ',')
            p++;
        if (*p == ']')
            break;
        if (*p != '{') {
            fprintf(err, "tape.json records parse error\n");
            free(json);
            free(m->recs);
            return -1;
        }
        obj = p;
        p = strchr(p, '}');
        if (!p) {
            free(json);
            free(m->recs);
            return -1;
        }
        p++;
        if (json_find_number_at(obj, "tick", &tick) != 0 || tick < 1
            || tick > m->ticks) {
            fprintf(err, "tape.json bad record tick\n");
            free(json);
            free(m->recs);
            return -1;
        }
        r = &m->recs[m->n_rec];
        r->tick = (int32_t)tick;
        if (json_find_string_at(obj, "digest", r->digest, sizeof(r->digest)) != 0)
            r->digest[0] = 0;
        if (json_find_number_at(obj, "rand_draws", &draws) != 0)
            r->rand_draws = 0;
        else
            r->rand_draws = draws;
        if (json_find_string_at(obj, "rand_state", r->rand_state,
                                sizeof(r->rand_state)) != 0)
            r->rand_state[0] = 0;
        m->n_rec++;
        if (m->n_rec > m->ticks) {
            fprintf(err, "tape.json extra records\n");
            free(json);
            free(m->recs);
            return -1;
        }
    }
    free(json);
    if (m->n_rec != m->ticks) {
        fprintf(err, "tape.json records %d != ticks %d\n", (int)m->n_rec,
                (int)m->ticks);
        return -1;
    }
    return 0;
}

static char *trim_field(char *s)
{
    size_t n;
    while (*s == ' ' || *s == '\t')
        s++;
    n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = 0;
    return s;
}

static int parse_flag(const char *text, int *out)
{
    if (strcmp(text, "1") == 0 || strcmp(text, "true") == 0) {
        *out = 1;
        return 0;
    }
    if (strcmp(text, "0") == 0 || strcmp(text, "false") == 0) {
        *out = 0;
        return 0;
    }
    return -1;
}

static int parse_action_line(const char *text, tr_tick_action_t *line, FILE *err,
                             int line_no)
{
    char buf[1024];
    char *parts[8];
    int n = 0;
    char *p;
    char *save;
    size_t i;
    int flag;
    int any_hotbar = 0;

    memset(line, 0, sizeof(*line));
    if (strlen(text) >= sizeof(buf)) {
        fprintf(err, "tape line %d too long\n", line_no);
        return -1;
    }
    memcpy(buf, text, strlen(text) + 1);
    p = buf;
    while (n < 7) {
        save = p;
        while (*p && *p != ',')
            p++;
        parts[n++] = save;
        if (*p == 0)
            break;
        *p++ = 0;
    }
    if (n != 7) {
        fprintf(err, "tape line %d must have 7 fields\n", line_no);
        return -1;
    }
    for (i = 0; i < 7; i++)
        parts[i] = trim_field(parts[i]);
    {
        char *end = NULL;
        long tick = strtol(parts[0], &end, 10);
        if (!end || *end != 0 || tick < 0) {
            fprintf(err, "tape line %d has a bad tick\n", line_no);
            return -1;
        }
        line->tick = (int32_t)tick;
    }
    {
        char *keys = parts[1];
        while (*keys == ' ' || *keys == '\t')
            keys++;
        if (*keys) {
            char *tok = keys;
            while (tok && *tok) {
                char *plus = strchr(tok, '+');
                if (plus)
                    *plus = 0;
                while (*tok == ' ' || *tok == '\t')
                    tok++;
                if (*tok) {
                    if (strcmp(tok, "left") == 0)
                        line->left = 1;
                    else if (strcmp(tok, "right") == 0)
                        line->right = 1;
                    else if (strcmp(tok, "up") == 0)
                        line->up = 1;
                    else if (strcmp(tok, "down") == 0)
                        line->down = 1;
                    else if (strcmp(tok, "jump") == 0)
                        line->jump = 1;
                    else if (strcmp(tok, "use") == 0)
                        line->use = 1;
                    else if (strcmp(tok, "interact") == 0)
                        line->interact = 1;
                    else if (strcmp(tok, "grapple") == 0)
                        line->grapple = 1;
                    else if (strcmp(tok, "quickheal") == 0)
                        line->quickheal = 1;
                    else if (strcmp(tok, "quickmana") == 0)
                        line->quickmana = 1;
                    else if (strcmp(tok, "quickbuff") == 0)
                        line->quickbuff = 1;
                    else if (strcmp(tok, "throw") == 0)
                        line->throw_key = 1;
                    else if (strcmp(tok, "mount") == 0)
                        line->mount = 1;
                    else if (strcmp(tok, "torch") == 0)
                        line->torch = 1;
                    else if (strncmp(tok, "hotbar", 6) == 0) {
                        int slot;
                        if (strcmp(tok, "hotbar10") == 0)
                            slot = 9;
                        else if (tok[6] >= '1' && tok[6] <= '9' && tok[7] == 0)
                            slot = tok[6] - '1';
                        else {
                            fprintf(err, "unknown tape key '%s'\n", tok);
                            return -1;
                        }
                        line->hotbar[slot] = 1;
                        line->selected_item = slot;
                    } else {
                        fprintf(err, "unknown tape key '%s'\n", tok);
                        return -1;
                    }
                }
                if (!plus)
                    break;
                tok = plus + 1;
            }
        }
    }
    if (strncmp(parts[2], "npc", 3) == 0) {
        /* Oracle 0093: "npcN" in both mouse fields aims at Main.npc[N]. */
        char *end = NULL;
        long an = strtol(parts[2] + 3, &end, 10);
        if (!end || *end != 0 || end == parts[2] + 3 || an < 0 || an >= 200
            || strcmp(parts[2], parts[3]) != 0) {
            fprintf(err, "tape line %d has a bad npc aim (npcN in both mouse fields, N 0..199)\n",
                    line_no);
            return -1;
        }
        line->aim_npc1 = (int32_t)an + 1;
    } else {
        char *end = NULL;
        long mx = strtol(parts[2], &end, 10);
        if (!end || *end != 0) {
            fprintf(err, "tape line %d has a bad mouse_x\n", line_no);
            return -1;
        }
        line->mouse_x = (int32_t)mx;
        end = NULL;
        mx = strtol(parts[3], &end, 10);
        if (!end || *end != 0) {
            fprintf(err, "tape line %d has a bad mouse_y\n", line_no);
            return -1;
        }
        line->mouse_y = (int32_t)mx;
    }
    if (parse_flag(parts[4], &flag) != 0) {
        fprintf(err, "tape line %d has a bad mouse_left\n", line_no);
        return -1;
    }
    line->mouse_left = flag ? 1u : 0u;
    if (parse_flag(parts[5], &flag) != 0) {
        fprintf(err, "tape line %d has a bad mouse_right\n", line_no);
        return -1;
    }
    line->mouse_right = flag ? 1u : 0u;
    {
        char *end = NULL;
        long sel = strtol(parts[6], &end, 10);
        if (!end || *end != 0 || sel < 0) {
            fprintf(err, "tape line %d has a bad selected_item\n", line_no);
            return -1;
        }
        for (i = 0; i < 10; i++) {
            if (line->hotbar[i])
                any_hotbar = 1;
        }
        if (!any_hotbar)
            line->selected_item = (int32_t)sel;
    }
    return 0;
}

/* Oracle 0093 one-shot harness sets, "@T npc[N].life = V": before tape
 * tick T (0-based, as action lines) Main.npc[N].life = V; the NPC must be
 * active. Oracle 0106 adds "@T npc[N].teleport = X,Y,STYLE,EXTRA" and
 * "@T player.teleport = X,Y,STYLE,EXTRA" (NPC.Teleport / the local
 * player's Player.Teleport to world (X, Y)). LuminiteTickTape.ParseDirective. */
enum { TAPE_DIRECTIVE_CAP = 256 };
enum { DIR_LIFE = 0, DIR_NPC_TELEPORT = 1, DIR_PLAYER_TELEPORT = 2, DIR_SPAWN_TRAVEL_NPC = 3,
       DIR_START_SLIME_RAIN = 4, DIR_STOP_SLIME_RAIN = 5 };
static int32_t g_dir_tick[TAPE_DIRECTIVE_CAP];
static int32_t g_dir_kind[TAPE_DIRECTIVE_CAP];
static int32_t g_dir_slot[TAPE_DIRECTIVE_CAP];
static int32_t g_dir_life[TAPE_DIRECTIVE_CAP];
static int32_t g_dir_tp[TAPE_DIRECTIVE_CAP][4];
static int g_dir_n;
/* --set ticks=N below the tape's length (a replay cut short, as lane checks
 * and run-sweep pass 2 do at the first failing tick): actions and
 * directives past the cut are dropped instead of rejected. */
static int g_tape_cut;

/* "X,Y,STYLE,EXTRA" (EXTRA optional, 0). */
static int parse_teleport_args(const char *q, int32_t out[4])
{
    char *end;
    int k;

    out[3] = 0;
    for (k = 0; k < 4; k++) {
        long v = strtol(q, &end, 10);
        if (end == q || v < INT32_MIN || v > INT32_MAX)
            return -1;
        out[k] = (int32_t)v;
        if (*end == 0)
            return k >= 2 ? 0 : -1;
        if (*end != ',')
            return -1;
        q = end + 1;
    }
    return -1;
}

static int parse_directive(const char *text, int32_t ticks, FILE *err, int line_no)
{
    char buf[256];
    size_t i;
    size_t o = 0;
    long tick;
    long slot;
    long life;
    char *end = NULL;
    char *q;

    tick = strtol(text + 1, &end, 10);
    if (!end || end == text + 1 || (*end != ' ' && *end != '\t') || tick < 0) {
        fprintf(err, "tape line %d: directive must start with @TICK\n", line_no);
        return -1;
    }
    for (i = 0; end[i] && o + 1 < sizeof(buf); i++) {
        if (end[i] != ' ' && end[i] != '\t')
            buf[o++] = end[i];
    }
    buf[o] = 0;
    if (g_dir_n >= TAPE_DIRECTIVE_CAP) {
        fprintf(err, "tape line %d: more than %d directives\n", line_no, TAPE_DIRECTIVE_CAP);
        return -1;
    }
    life = 0;
    if (strcmp(buf, "callWorldGen.SpawnTravelNPC") == 0) {
        /* Oracle 0113: WorldGen.SpawnTravelNPC on that tick, without the
         * dayRate / 108000 roll of Main.UpdateTime (Main.cs 56420). */
        g_dir_kind[g_dir_n] = DIR_SPAWN_TRAVEL_NPC;
        slot = 0;
    } else if (strcmp(buf, "callMain.StartSlimeRain") == 0) {
        /* Oracle 0121: Main.StartSlimeRain (announce true) on that tick. */
        g_dir_kind[g_dir_n] = DIR_START_SLIME_RAIN;
        slot = 0;
    } else if (strcmp(buf, "callMain.StopSlimeRain") == 0) {
        /* Oracle 0121: Main.StopSlimeRain (announce true) on that tick. */
        g_dir_kind[g_dir_n] = DIR_STOP_SLIME_RAIN;
        slot = 0;
    } else if (strncmp(buf, "player.teleport=", 16) == 0) {
        if (parse_teleport_args(buf + 16, g_dir_tp[g_dir_n]) != 0)
            goto bad;
        g_dir_kind[g_dir_n] = DIR_PLAYER_TELEPORT;
        slot = 0;
    } else {
        if (strncmp(buf, "npc[", 4) != 0)
            goto bad;
        slot = strtol(buf + 4, &q, 10);
        if (q == buf + 4 || slot < 0 || slot >= 200)
            goto bad;
        if (strncmp(q, "].teleport=", 11) == 0) {
            if (parse_teleport_args(q + 11, g_dir_tp[g_dir_n]) != 0)
                goto bad;
            g_dir_kind[g_dir_n] = DIR_NPC_TELEPORT;
        } else {
            if (strncmp(q, "].life=", 7) != 0)
                goto bad;
            life = strtol(q + 7, &end, 10);
            if (end == q + 7 || *end != 0 || life < 0 || life > INT32_MAX)
                goto bad;
            g_dir_kind[g_dir_n] = DIR_LIFE;
        }
    }
    if (tick >= ticks) {
        if (g_tape_cut)
            return 0;
        fprintf(err, "tape tick %d is outside ticks=%d\n", (int)tick, (int)ticks);
        return -1;
    }
    g_dir_tick[g_dir_n] = (int32_t)tick;
    g_dir_slot[g_dir_n] = (int32_t)slot;
    g_dir_life[g_dir_n] = (int32_t)life;
    g_dir_n++;
    return 0;
bad:
    fprintf(err, "tape line %d: directives are \"@T npc[N].life = V\", \"@T npc[N].teleport = X,Y,STYLE[,EXTRA]\", \"@T player.teleport = X,Y,STYLE[,EXTRA]\", \"@T call WorldGen.SpawnTravelNPC\", \"@T call Main.StartSlimeRain\" and \"@T call Main.StopSlimeRain\" (N 0..199, V >= 0)\n",
            line_no);
    return -1;
}

static int load_actions(const char *path, int32_t ticks, tr_tick_action_t *out,
                        FILE *err)
{
    FILE *f;
    char line[2048];
    int line_no = 0;
    tr_tick_action_t *by_tick;
    tr_tick_action_t prev;
    int32_t i;
    int max_tick = -1;

    for (i = 0; i < ticks; i++)
        tr_tick_action_idle(&out[i]);
    if (!path || path[0] == 0)
        return 0;
    f = fopen(path, "r");
    if (!f) {
        fprintf(err, "tape file not found: %s\n", path);
        return -1;
    }
    by_tick = (tr_tick_action_t *)calloc((size_t)ticks, sizeof(*by_tick));
    if (!by_tick) {
        fclose(f);
        return -1;
    }
    {
        uint8_t *seen = (uint8_t *)calloc((size_t)ticks, 1);
        if (!seen) {
            free(by_tick);
            fclose(f);
            return -1;
        }
        while (fgets(line, sizeof(line), f)) {
            char *p = line;
            size_t n;
            tr_tick_action_t a;
            line_no++;
            while (*p == ' ' || *p == '\t')
                p++;
            n = strlen(p);
            while (n > 0 && (p[n - 1] == '\n' || p[n - 1] == '\r'))
                p[--n] = 0;
            if (n == 0 || p[0] == '#')
                continue;
            if (p[0] == '@') {
                if (parse_directive(p, ticks, err, line_no) != 0) {
                    free(seen);
                    free(by_tick);
                    fclose(f);
                    return -1;
                }
                continue;
            }
            if (parse_action_line(p, &a, err, line_no) != 0) {
                free(seen);
                free(by_tick);
                fclose(f);
                return -1;
            }
            if (a.tick >= ticks && g_tape_cut)
                continue;
            if (a.tick >= ticks) {
                fprintf(err, "tape tick %d is outside ticks=%d\n", (int)a.tick,
                        (int)ticks);
                free(seen);
                free(by_tick);
                fclose(f);
                return -1;
            }
            if (seen[a.tick]) {
                fprintf(err, "duplicate tape tick %d\n", (int)a.tick);
                free(seen);
                free(by_tick);
                fclose(f);
                return -1;
            }
            seen[a.tick] = 1;
            by_tick[a.tick] = a;
            if ((int)a.tick > max_tick)
                max_tick = (int)a.tick;
        }
        fclose(f);
        tr_tick_action_idle(&prev);
        for (i = 0; i < ticks; i++) {
            if (seen[i])
                prev = by_tick[i];
            out[i] = prev;
            out[i].tick = i;
        }
        free(seen);
        free(by_tick);
        (void)max_tick;
        return 0;
    }
}

static int join2(char *dst, size_t cap, const char *a, const char *b)
{
    int n = snprintf(dst, cap, "%s/%s", a, b);
    if (n < 0 || (size_t)n >= cap)
        return -1;
    return 0;
}

/* Oracle strip 0096 writes tape/aux.jsonl: per digest tick, a hash of each
 * field the tick schema skips as presentation but that may be simulation
 * state (Main.travelShop, sitting/sleeping managers, BestiaryTracker,
 * LocalGolfState, Dust.customData). The port models none of them, so the
 * check is: report every field whose oracle hash changed after tick 0, as
 * "AUX <field> changed by tick N". Outside the root digest; never fails
 * the run. Returns the number of changed fields. */
/* Fields the port models, compared at digest ticks against aux.jsonl
 * (fail on mismatch). The tick-0 hash must be the port's initial (empty)
 * encoding; when it is not, the oracle started with state the scenario
 * checkpoint does not carry and the field is not compared. */
enum { AUX_CAP = 4096 };
static int32_t g_aux_tick[AUX_CAP];
static char g_aux_bestiary[AUX_CAP][17];
static char g_aux_travel[AUX_CAP][17];
static int32_t g_aux_n;
static int g_aux_bestiary_on;
static int g_aux_travel_on;
static int g_aux_travel_compared;

/* Oracle strip 0117 aux fields: built here as the same text and hashed the
 * same way (SHA-256, first 8 bytes hex). Each is compared at digest ticks
 * when the oracle's tick-0 hash equals the port's start. */
enum { AUX_X_HIT_TILE = 0, AUX_X_CLOUD_BG = 1, AUX_X_MOUNT_DATA = 2, AUX_X_PORTAL_CD = 3, AUX_X_LUCY = 4, AUX_X_PREVIEW = 5, AUX_X_N = 6 };
static const char *const k_aux_x_name[AUX_X_N] = { "hitTile", "cloudBG", "mountData", "portalCooldown", "lucyAxe", "objectPreview" };
static char g_aux_x[AUX_X_N][AUX_CAP][17];
static int g_aux_x_on[AUX_X_N];

static int32_t f32_bits(float f)
{
    int32_t b;
    memcpy(&b, &f, sizeof(b));
    return b;
}

static size_t aux_x_text(const tr_tick_sim_t *sim, int k, char *out, size_t cap)
{
    int n = 0;
    size_t o = 0;
    if (k == AUX_X_HIT_TILE)
        return tr_player_hit_tile_aux_text(sim, out, cap);
    if (k == AUX_X_LUCY) /* oracle 0133: LucyAxeMessage statics */
        return tr_player_lucy_aux_text(sim, out, cap);
    if (k == AUX_X_PREVIEW) /* oracle 0134: TileObject.objectPreview._data */
        return tr_player_object_preview_aux_text((tr_tick_sim_t *)sim, out, cap);
    if (k == AUX_X_PORTAL_CD) {
        /* Oracle 0120: PortalHelper.PortalCooldownForPlayers. The port
         * decrements lazily against Main._gameUpdateCount
         * (portal.c portal_sync_cooldowns); the oracle's value is the
         * synced one. */
        uint32_t el = sim->world.game_update_count - sim->portal_cd_stamp;
        int i;
        for (i = 0; i < 256; i++) {
            int64_t v = sim->portal_cooldown_players[i];
            if (v > 0) {
                v -= (int64_t)el;
                if (v < 0)
                    v = 0;
            }
            n = snprintf(out + o, cap - o, "%d,", (int)v);
            if (n < 0 || (size_t)n >= cap - o)
                return 0;
            o += (size_t)n;
        }
        return o;
    }
    if (k == AUX_X_CLOUD_BG) {
        n = snprintf(out, cap, "a=%d;al=%d", (int)f32_bits(sim->client.cloud_bg_active),
                     (int)f32_bits(sim->client.cloud_bg_alpha));
        return (n < 0 || (size_t)n >= cap) ? 0 : (size_t)n;
    }
    {
        int32_t w = sim->world.my_player;
        int i;
        if (w < 0 || w >= TR_TICK_SIM_PLAYER_CAP)
            return 0;
        if (!sim->mount_drill[w].has) {
            n = snprintf(out, cap, "%s", sim->mount_specific_flag[w] ? "bool:1" : "none");
            return (n < 0 || (size_t)n >= cap) ? 0 : (size_t)n;
        }
        n = snprintf(out, cap, "drill:%d,%d,%d,%d,%d,%d;",
                     (int)f32_bits(sim->mount_drill[w].diode_rotation_target),
                     (int)f32_bits(sim->mount_drill[w].diode_rotation),
                     (int)f32_bits(sim->mount_drill[w].outer_ring_rotation),
                     (int)sim->mount_drill[w].beam_cooldown,
                     (int)f32_bits(sim->mount_drill[w].crosshair.x),
                     (int)f32_bits(sim->mount_drill[w].crosshair.y));
        if (n < 0 || (size_t)n >= cap)
            return 0;
        o = (size_t)n;
        for (i = 0; i < 8; i++) {
            n = snprintf(out + o, cap - o, "%d,%d,%d,%d;", (int)sim->mount_drill[w].beams[i].x,
                         (int)sim->mount_drill[w].beams[i].y,
                         (int)sim->mount_drill[w].beams[i].cooldown,
                         (int)sim->mount_drill[w].beams[i].last_purpose);
            if (n < 0 || (size_t)n >= cap - o)
                return 0;
            o += (size_t)n;
        }
        return o;
    }
}

static int aux_x_hash(const tr_tick_sim_t *sim, int k, char out[17])
{
    static char text[40000];
    unsigned char h[SHA256_DIGEST_LENGTH];
    size_t n = aux_x_text(sim, k, text, sizeof(text));
    int i;
    if (n == 0)
        return -1;
    if (getenv("LUMINITE_AUX_TEXT"))
        fprintf(stderr, "AUXTEXT %s %.*s\n", k_aux_x_name[k], (int)n, text);
    SHA256((const unsigned char *)text, n, h);
    for (i = 0; i < 8; i++)
        snprintf(out + 2 * i, 3, "%02x", h[i]);
    return 0;
}

/* LuminiteTickAux's hash of Main.travelShop: Enc of an int[40] is "[" then
 * "v," per entry then "]", SHA-256, first 8 bytes as lowercase hex. */
static void travel_shop_aux_hash(const tr_tick_sim_t *sim, char out[17])
{
    char text[40 * 12 + 4];
    unsigned char h[SHA256_DIGEST_LENGTH];
    size_t o = 0;
    int i;
    text[o++] = '[';
    for (i = 0; i < 40; i++)
        o += (size_t)snprintf(text + o, sizeof(text) - o, "%d,", (int)sim->travel_shop[i]);
    text[o++] = ']';
    SHA256((const unsigned char *)text, o, h);
    for (i = 0; i < 8; i++)
        snprintf(out + 2 * i, 3, "%02x", h[i]);
}

static void aux_value(const char *line, const char *key, char out[17])
{
    char pat[64];
    const char *p;
    out[0] = 0;
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    p = strstr(line, pat);
    if (!p)
        return;
    p += strlen(pat);
    snprintf(out, 17, "%.16s", p);
}

static void aux_load(const char *tape_dir, const tr_tick_sim_t *sim)
{
    char path[TR_TICK_TAPE_PATH];
    char *buf = NULL;
    size_t n = 0;
    char *line;
    char *save = NULL;
    char mine[17];

    g_aux_n = 0;
    g_aux_bestiary_on = 0;
    g_aux_travel_on = 0;
    if (join2(path, sizeof(path), tape_dir, "aux.jsonl") != 0 || read_all(path, &buf, &n) != 0)
        return;
    for (line = strtok_r(buf, "\n", &save); line && g_aux_n < AUX_CAP;
         line = strtok_r(NULL, "\n", &save)) {
        long tick = -1;
        if (json_find_number_at(line, "tick", &tick) != 0)
            continue;
        g_aux_tick[g_aux_n] = (int32_t)tick;
        aux_value(line, "BestiaryTracker", g_aux_bestiary[g_aux_n]);
        aux_value(line, "travelShop", g_aux_travel[g_aux_n]);
        {
            int k;
            for (k = 0; k < AUX_X_N; k++)
                aux_value(line, k_aux_x_name[k], g_aux_x[k][g_aux_n]);
        }
        g_aux_n++;
    }
    free(buf);
    {
        int k;
        for (k = 0; k < AUX_X_N; k++) {
            g_aux_x_on[k] = 0;
            if (g_aux_n == 0 || g_aux_tick[0] != 0 || !g_aux_x[k][0][0])
                continue;
            if (aux_x_hash(sim, k, mine) == 0 && strcmp(mine, g_aux_x[k][0]) == 0)
                g_aux_x_on[k] = 1;
            else
                fprintf(stderr, "aux: %s starts at %s, not the port's %s; not compared\n",
                        k_aux_x_name[k], g_aux_x[k][0], mine);
        }
    }
    if (g_aux_n > 0 && g_aux_tick[0] == 0 && g_aux_travel[0][0]) {
        travel_shop_aux_hash(sim, mine);
        if (strcmp(mine, g_aux_travel[0]) == 0)
            g_aux_travel_on = 1;
        else
            fprintf(stderr, "aux: travelShop starts at %s (the oracle's boot roll), not the port's %s; compared once SetupTravelShop runs\n",
                    g_aux_travel[0], mine);
    }
    if (g_aux_n > 0 && g_aux_tick[0] == 0 && tr_bestiary_aux_hash(sim, mine) == 0) {
        if (strcmp(mine, g_aux_bestiary[0]) == 0)
            g_aux_bestiary_on = 1;
        else
            fprintf(stderr, "aux: BestiaryTracker starts at %s, not the empty %s; not compared\n",
                    g_aux_bestiary[0], mine);
    }
}

static int aux_check(const tr_tick_sim_t *sim, int32_t tick, FILE *err)
{
    int32_t i;
    char mine[17];
    {
        int k;
        for (k = 0; k < AUX_X_N; k++) {
            if (!g_aux_x_on[k])
                continue;
            for (i = 0; i < g_aux_n; i++) {
                if (g_aux_tick[i] != tick)
                    continue;
                if (aux_x_hash(sim, k, mine) != 0) {
                    fprintf(err, "FAIL tick=%d aux %s encoding overflow\n", (int)tick, k_aux_x_name[k]);
                    return -1;
                }
                if (strcmp(mine, g_aux_x[k][i]) != 0) {
                    fprintf(err, "FAIL tick=%d aux %s expected=%s actual=%s\n", (int)tick,
                            k_aux_x_name[k], g_aux_x[k][i], mine);
                    return -1;
                }
                break;
            }
        }
    }
    if (g_aux_travel_on || sim->travel_shop_set) {
        for (i = 0; i < g_aux_n; i++) {
            if (g_aux_tick[i] != tick)
                continue;
            travel_shop_aux_hash(sim, mine);
            if (strcmp(mine, g_aux_travel[i]) != 0) {
                fprintf(err, "FAIL tick=%d aux travelShop expected=%s actual=%s\n", (int)tick,
                        g_aux_travel[i], mine);
                return -1;
            }
            g_aux_travel_compared = 1;
            printf("aux: travelShop matches the oracle at tick %d\n", (int)tick);
            break;
        }
    }
    if (!g_aux_bestiary_on)
        return 0;
    for (i = 0; i < g_aux_n; i++) {
        if (g_aux_tick[i] != tick)
            continue;
        if (tr_bestiary_aux_hash(sim, mine) != 0) {
            fprintf(err, "FAIL tick=%d aux BestiaryTracker encoding overflow\n", (int)tick);
            return -1;
        }
        if (strcmp(mine, g_aux_bestiary[i]) != 0) {
            fprintf(err, "FAIL tick=%d aux BestiaryTracker expected=%s actual=%s\n", (int)tick,
                    g_aux_bestiary[i], mine);
            return -1;
        }
        return 0;
    }
    return 0;
}

static int aux_report(const char *tape_dir)
{
    char path[TR_TICK_TAPE_PATH];
    char *buf = NULL;
    size_t n = 0;
    char names[16][32];
    char first[16][24];
    int changed[16];
    int nf = 0;
    int nchanged = 0;
    int line_no = 0;
    char *line;
    char *save = NULL;

    if (join2(path, sizeof(path), tape_dir, "aux.jsonl") != 0 || read_all(path, &buf, &n) != 0)
        return 0;
    memset(changed, 0, sizeof(changed));
    for (line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save), line_no++) {
        long tick = -1;
        char *q = line;
        int k = 0;
        (void)json_find_number_at(line, "tick", &tick);
        while ((q = strstr(q, "\":\"")) != NULL && k < 16) {
            char *ks = q;
            char *ve;
            char key[32];
            char val[24];
            size_t kl;
            size_t vl;
            while (ks > line && ks[-1] != '"')
                ks--;
            kl = (size_t)(q - ks);
            ve = strchr(q + 3, '"');
            if (!ve)
                break;
            vl = (size_t)(ve - (q + 3));
            if (kl >= sizeof(key) || vl >= sizeof(val)) {
                q = ve;
                continue;
            }
            memcpy(key, ks, kl);
            key[kl] = 0;
            memcpy(val, q + 3, vl);
            val[vl] = 0;
            if (line_no == 0) {
                memcpy(names[nf], key, kl + 1);
                memcpy(first[nf], val, vl + 1);
                nf++;
            } else if (k < nf && !changed[k] && strcmp(names[k], key) == 0
                       && strcmp(first[k], val) != 0
                       && !(g_aux_bestiary_on && strcmp(key, "BestiaryTracker") == 0)
                       && !((g_aux_travel_on || g_aux_travel_compared) && strcmp(key, "travelShop") == 0)
                       && !(g_aux_x_on[AUX_X_HIT_TILE] && strcmp(key, "hitTile") == 0)
                       && !(g_aux_x_on[AUX_X_CLOUD_BG] && strcmp(key, "cloudBG") == 0)
                       && !(g_aux_x_on[AUX_X_MOUNT_DATA] && strcmp(key, "mountData") == 0)
                       && !(g_aux_x_on[AUX_X_PORTAL_CD] && strcmp(key, "portalCooldown") == 0)
                       && !(g_aux_x_on[AUX_X_LUCY] && strcmp(key, "lucyAxe") == 0)
                       && !(g_aux_x_on[AUX_X_PREVIEW] && strcmp(key, "objectPreview") == 0)) {
                changed[k] = 1;
                nchanged++;
                printf("AUX %s changed by tick %ld (oracle state outside the root digest; not modeled)\n",
                       key, tick);
            }
            k++;
            q = ve;
        }
    }
    free(buf);
    return nchanged;
}

/* Content-addressed tile chunks for an oracle recapture. write_mutated
 * records hashes but does not persist mutated chunk files. */
static int write_dump_chunks(tr_tick_checkpoint_t *ck, const char *store)
{
    static uint8_t buf[(size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_CHUNK_SIZE
                       * (size_t)TR_CK_TILE_BYTES];
    int32_t i;

    if (!ck || !store || !ck->chunks || !ck->world.tile_type)
        return -1;
    if (mkdir(store, 0755) != 0 && errno != EEXIST)
        return -1;
    for (i = 0; i < ck->chunk_count; i++) {
        tr_ck_chunk_t *ch = &ck->chunks[i];
        char path[TR_TICK_TAPE_PATH];
        FILE *f;
        int32_t x;
        int32_t y;
        size_t o = 0;
        size_t want;

        want = (size_t)ch->width * (size_t)ch->height
            * (size_t)TR_CK_TILE_BYTES;
        if (want > sizeof(buf) || ch->digest_hex[0] == 0)
            return -1;
        for (x = 0; x < ch->width; x++) {
            for (y = 0; y < ch->height; y++) {
                size_t id = tr_tile_id(&ck->world, ch->x + x, ch->y + y);
                tr_tile_encode(&ck->world, id, buf + o);
                o += (size_t)TR_TILE_RECORD_BYTES;
            }
        }
        if (o != want)
            return -1;
        if (join2(path, sizeof(path), store, ch->digest_hex) != 0)
            return -1;
        f = fopen(path, "wb");
        if (!f)
            return -1;
        if (fwrite(buf, 1, o, f) != o) {
            fclose(f);
            return -1;
        }
        fclose(f);
    }
    return 0;
}

static double wall_seconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int dir_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int tile_differs(const tr_tick_checkpoint_t *got,
                        const tr_tick_checkpoint_t *want, size_t id)
{
    return got->world.tile_type[id] != want->world.tile_type[id]
        || got->world.wall_type[id] != want->world.wall_type[id]
        || got->world.liquid[id].amount != want->world.liquid[id].amount
        || got->world.liquid[id].flags != want->world.liquid[id].flags
        || got->world.visibility[id] != want->world.visibility[id]
        || got->world.state[id].frame_x != want->world.state[id].frame_x
        || got->world.state[id].frame_y != want->world.state[id].frame_y
        || got->world.state[id].bits != want->world.state[id].bits;
}

static void print_tile_pair(const char *tag, int32_t x, int32_t y,
                            const tr_tick_checkpoint_t *got,
                            const tr_tick_checkpoint_t *want)
{
    size_t id;
    if (x < 0 || y < 0 || x >= got->width || y >= got->height)
        return;
    id = tr_tile_id(&got->world, x, y);
    fprintf(stderr,
            "%s %d,%d native t=%u w=%u liq=%u lf=%u vis=%u fx=%d fy=%d bits=%08x  oracle t=%u w=%u liq=%u lf=%u vis=%u fx=%d fy=%d bits=%08x%s\n",
            tag, x, y,
            (unsigned)got->world.tile_type[id],
            (unsigned)got->world.wall_type[id],
            (unsigned)got->world.liquid[id].amount,
            (unsigned)got->world.liquid[id].flags,
            (unsigned)got->world.visibility[id],
            (int)got->world.state[id].frame_x,
            (int)got->world.state[id].frame_y,
            (unsigned)got->world.state[id].bits,
            (unsigned)want->world.tile_type[id],
            (unsigned)want->world.wall_type[id],
            (unsigned)want->world.liquid[id].amount,
            (unsigned)want->world.liquid[id].flags,
            (unsigned)want->world.visibility[id],
            (int)want->world.state[id].frame_x,
            (int)want->world.state[id].frame_y,
            (unsigned)want->world.state[id].bits,
            tile_differs(got, want, id) ? " DIFF" : "");
}

static void print_first_tile(const tr_tick_checkpoint_t *got,
                             const tr_tick_checkpoint_t *want)
{
    int32_t x, y;
    int32_t first_x = -1, first_y = -1;
    int printed = 0;
    int total = 0;
    int type_change = 0;
    int frame_only = 0;
    int dx, dy;
    if (!got->world_owned || !want->world_owned
        || !got->world.tile_type || !want->world.tile_type)
        return;
    if (got->width != want->width || got->height != want->height)
        return;
    for (x = 0; x < got->width; x++) {
        for (y = 0; y < got->height; y++) {
            size_t id = tr_tile_id(&got->world, x, y);
            if (!tile_differs(got, want, id))
                continue;
            total++;
            if (got->world.tile_type[id] != want->world.tile_type[id]
                || got->world.wall_type[id] != want->world.wall_type[id]
                || got->world.liquid[id].amount != want->world.liquid[id].amount
                || got->world.liquid[id].flags != want->world.liquid[id].flags
                || got->world.visibility[id] != want->world.visibility[id]
                || got->world.state[id].bits != want->world.state[id].bits)
                type_change++;
            else
                frame_only++;
            if (first_x < 0) {
                first_x = x;
                first_y = y;
            }
            if (printed < 40) {
                print_tile_pair("tile", x, y, got, want);
                printed++;
            }
        }
    }
    fprintf(stderr, "tile diffs total=%d frame_only=%d other=%d first=%d,%d\n",
            total, frame_only, type_change, first_x, first_y);
    if (first_x < 0)
        return;
    for (dy = -2; dy <= 2; dy++) {
        for (dx = -2; dx <= 2; dx++)
            print_tile_pair("nb", first_x + dx, first_y + dy, got, want);
    }
}

static int value_equal(const tr_ck_value_t *a, const tr_ck_value_t *b,
                       char *path, size_t cap, const char *sec)
{
    int32_t i;
    if (!a || !b)
        return 0;
    if (a->kind != b->kind) {
        fprintf(stderr, "field %s.%s kind native=%d oracle=%d\n",
                sec, path, (int)a->kind, (int)b->kind);
        return 0;
    }
    switch (a->kind) {
    case TR_CK_KIND_NULL:
        return 1;
    case TR_CK_KIND_BOOL:
        if (a->b != b->b) {
            fprintf(stderr, "field %s.%s expected=%s actual=%s\n",
                    sec, path, b->b ? "true" : "false", a->b ? "true" : "false");
            return 0;
        }
        return 1;
    case TR_CK_KIND_I32:
        if (a->u.i32 != b->u.i32) {
            fprintf(stderr, "field %s.%s expected=%d actual=%d\n",
                    sec, path, (int)b->u.i32, (int)a->u.i32);
            return 0;
        }
        return 1;
    case TR_CK_KIND_U32:
        if (a->u.u32 != b->u.u32) {
            fprintf(stderr, "field %s.%s expected=%u actual=%u\n",
                    sec, path, (unsigned)b->u.u32, (unsigned)a->u.u32);
            return 0;
        }
        return 1;
    case TR_CK_KIND_I64:
        if (a->u.i64 != b->u.i64) {
            fprintf(stderr, "field %s.%s expected=%" PRId64 " actual=%" PRId64 "\n",
                    sec, path, b->u.i64, a->u.i64);
            return 0;
        }
        return 1;
    case TR_CK_KIND_U64:
        if (a->u.u64 != b->u.u64) {
            fprintf(stderr, "field %s.%s expected=%" PRIu64 " actual=%" PRIu64 "\n",
                    sec, path, b->u.u64, a->u.u64);
            return 0;
        }
        return 1;
    case TR_CK_KIND_F32:
        if (memcmp(&a->u.f32, &b->u.f32, 4) != 0) {
            uint32_t ea, aa;
            memcpy(&ea, &b->u.f32, 4);
            memcpy(&aa, &a->u.f32, 4);
            fprintf(stderr, "field %s.%s expected=%08x actual=%08x\n",
                    sec, path, ea, aa);
            return 0;
        }
        return 1;
    case TR_CK_KIND_F64:
        if (memcmp(&a->u.f64, &b->u.f64, 8) != 0) {
            uint64_t ea, aa;
            memcpy(&ea, &b->u.f64, 8);
            memcpy(&aa, &a->u.f64, 8);
            fprintf(stderr, "field %s.%s expected=%016" PRIx64 " actual=%016" PRIx64 "\n",
                    sec, path, ea, aa);
            return 0;
        }
        return 1;
    case TR_CK_KIND_VEC2: {
        if (memcmp(&a->u.vec2, &b->u.vec2, sizeof(a->u.vec2)) != 0) {
            uint32_t ex, ey, ax, ay;
            memcpy(&ex, &b->u.vec2.x, 4);
            memcpy(&ey, &b->u.vec2.y, 4);
            memcpy(&ax, &a->u.vec2.x, 4);
            memcpy(&ay, &a->u.vec2.y, 4);
            fprintf(stderr, "field %s.%s expected=vec2:%08x,%08x actual=vec2:%08x,%08x\n",
                    sec, path, ex, ey, ax, ay);
            return 0;
        }
        return 1;
    }
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
        if (a->n != b->n) {
            fprintf(stderr, "field %s.%s count expected=%d actual=%d\n",
                    sec, path, (int)b->n, (int)a->n);
            return 0;
        }
        {
            int shown = 0;
            for (i = 0; i < a->n; i++) {
                char p2[768];
                snprintf(p2, sizeof(p2), "%s[%d]", path, (int)i);
                if (!value_equal(&a->u.seq.items[i], &b->u.seq.items[i], p2, cap, sec)) {
                    shown++;
                    if (shown >= 5)
                        return 0;
                }
            }
            if (shown)
                return 0;
        }
        return 1;
    case TR_CK_KIND_OBJECT:
        if (a->n != b->n) {
            fprintf(stderr, "field %s.%s count expected=%d actual=%d\n",
                    sec, path, (int)b->n, (int)a->n);
            return 0;
        }
        for (i = 0; i < a->n; i++) {
            char p2[768];
            const char *nm = a->u.object.names[i] ? a->u.object.names[i] : "?";
            snprintf(p2, sizeof(p2), "%s.%s", path, nm);
            if (!value_equal(&a->u.object.fields[i], &b->u.object.fields[i],
                             p2, cap, sec)) {
                int32_t k;
                for (k = 0; k < a->n; k++) {
                    const char *nm2 = a->u.object.names[k];
                    if (!nm2)
                        continue;
                    if (strcmp(nm2, "type") != 0 && strcmp(nm2, "stack") != 0
                        && strcmp(nm2, "whoAmI") != 0
                        && strcmp(nm2, "position") != 0)
                        continue;
                    snprintf(p2, sizeof(p2), "%s.%s", path, nm2);
                    (void)value_equal(&a->u.object.fields[k],
                                      &b->u.object.fields[k], p2, cap, sec);
                }
                return 0;
            }
        }
        return 1;
    default:
        if (a->n != b->n) {
            fprintf(stderr, "field %s.%s kind=%d n expected=%d actual=%d\n",
                    sec, path, (int)a->kind, (int)b->n, (int)a->n);
            return 0;
        }
        return 1;
    }
}

static void print_first_bin_field(const tr_tick_checkpoint_t *got,
                                  const tr_tick_checkpoint_t *want)
{
    static const char *const names[TR_TICK_BIN_SECTION_COUNT] = {
        "world_globals", "generation_globals", "structures",
        "collections", "work", "random"
    };
    int sec;
    int32_t i;
    char path[256];
    for (sec = 0; sec < TR_TICK_BIN_SECTION_COUNT; sec++) {
        const tr_ck_section_t *gs = &got->bin_section[sec];
        const tr_ck_section_t *ws = &want->bin_section[sec];
        if (gs->field_count != ws->field_count) {
            fprintf(stderr, "field %s count native=%d oracle=%d\n",
                    names[sec], (int)gs->field_count, (int)ws->field_count);
            return;
        }
        for (i = 0; i < gs->field_count; i++) {
            const char *gn = gs->fields[i].name ? gs->fields[i].name : "?";
            snprintf(path, sizeof(path), "%s", gn);
            if (!value_equal(&gs->fields[i].value, &ws->fields[i].value,
                             path, sizeof(path), names[sec]))
                return;
        }
    }
}

static void compare_oracle_checkpoint(const char *tick_dir,
                                      const tr_tick_checkpoint_t *native)
{
    void *mem = NULL;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t want;
    char err[512];
    char man[TR_TICK_TAPE_PATH];
    char *json = NULL;
    size_t n = 0;
    int rc;
    int sec;
    static const char *sec_names[8] = {
        "identity", "tiles", "world_globals", "generation_globals",
        "structures", "collections", "work", "random"
    };

    if (join2(man, sizeof(man), tick_dir, "manifest.json") != 0)
        return;
    if (read_all(man, &json, &n) == 0 && json) {
        const char *dig = strstr(json, "\"digests\":{");
        fprintf(stderr, "oracle checkpoint %s\n", tick_dir);
        if (dig) {
            for (sec = 0; sec < 8; sec++) {
                char pat[80];
                char hex[65];
                const char *p;
                size_t i = 0;
                snprintf(pat, sizeof(pat), "\"%s\":\"", sec_names[sec]);
                p = strstr(dig, pat);
                if (!p)
                    continue;
                p += strlen(pat);
                while (p[i] && p[i] != '"' && i < 64) {
                    hex[i] = p[i];
                    i++;
                }
                hex[i] = 0;
                fprintf(stderr, "oracle section %s %s\n", sec_names[sec], hex);
                if (strcmp(hex, native->section_hex[sec]) != 0)
                    fprintf(stderr, "section mismatch %s\n", sec_names[sec]);
            }
        }
        free(json);
    }

    mem = malloc(TR_TICK_TAPE_ARENA);
    if (!mem)
        return;
    tr_ck_arena_init(&arena, mem, TR_TICK_TAPE_ARENA);
    tr_tick_checkpoint_init(&want);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(tick_dir, &arena, &want, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "oracle checkpoint load failed rc=%d %s\n", rc, err);
        tr_tick_checkpoint_release(&want);
        free(mem);
        return;
    }
    print_first_tile(native, &want);
    print_first_bin_field(native, &want);
    tr_tick_checkpoint_release(&want);
    free(mem);
}

enum { COL_HASH_JOBS = 16 };
enum { COL_HASH_FORK = 1 }; /* COW snapshot of pack_retain for parallel SHA-256 */

typedef struct {
    pid_t pid;
    int fd;
    int32_t tick;
    char want[65];
    uint8_t section_digest[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN];
    int live;
} col_hash_job;

static col_hash_job g_col_jobs[COL_HASH_JOBS];
static int g_col_njobs;
static int g_col_hash_fail;

static int col_hash_root_hex(uint8_t sec[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN],
                             const uint8_t col[TR_CK_DIGEST_LEN], char hex[65])
{
    uint8_t cat[TR_CK_SECTION_COUNT * TR_CK_DIGEST_LEN];
    uint8_t root[TR_CK_DIGEST_LEN];
    int i;
    for (i = 0; i < TR_CK_SECTION_COUNT; i++) {
        const uint8_t *src = (i == TR_TICK_SEC_COLLECTIONS) ? col : sec[i];
        memcpy(cat + (size_t)i * (size_t)TR_CK_DIGEST_LEN, src, TR_CK_DIGEST_LEN);
    }
    tr_ck_sha256(cat, sizeof(cat), root);
    tr_ck_hex32(root, hex);
    return 0;
}

static int col_hash_collect_one(col_hash_job *j, char *got_hex, size_t hex_cap)
{
    uint8_t col[TR_CK_DIGEST_LEN];
    ssize_t n;
    int st;
    if (!j || !j->live)
        return -1;
    n = read(j->fd, col, sizeof(col));
    close(j->fd);
    j->fd = -1;
    if (waitpid(j->pid, &st, 0) != j->pid)
        st = 0;
    j->live = 0;
    g_col_njobs--;
    if (n != (ssize_t)sizeof(col) || !WIFEXITED(st) || WEXITSTATUS(st) != 0)
        return -1;
    col_hash_root_hex(j->section_digest, col, got_hex);
    (void)hex_cap;
    return 0;
}

static int col_hash_drain_cmp(FILE *err)
{
    int i;
    for (i = 0; i < COL_HASH_JOBS; i++) {
        char got[65];
        col_hash_job *j = &g_col_jobs[i];
        if (!j->live)
            continue;
        if (col_hash_collect_one(j, got, sizeof(got)) != 0) {
            fprintf(err, "FAIL tick=%d collections-hash child\n", (int)j->tick);
            return -1;
        }
        if (j->want[0] && strcmp(got, j->want) != 0) {
            fprintf(err, "FAIL tick=%d digest expected=%s actual=%s\n",
                    (int)j->tick, j->want, got);
            if (getenv("TICK_SEC_DIFF")) {
                int si;
                for (si = 0; si < TR_CK_SECTION_COUNT; si++) {
                    char h[65];
                    tr_ck_hex32(j->section_digest[si], h);
                    fprintf(err, "SEC %d actual=%s\n", si, h);
                }
            }
            return -1;
        }
    }
    return 0;
}

static void col_hash_drain_hook(void)
{
    if (col_hash_drain_cmp(stderr) != 0)
        g_col_hash_fail = 1;
}

static int col_hash_submit(tr_tick_checkpoint_t *ck, int32_t tick, const char *want,
                           FILE *err)
{
    int i;
    int p[2];
    pid_t pid;
    col_hash_job *j = NULL;

    /* Debug probe: dump the retained pack at every digest tick. */
    {
        const char *dp = getenv("TICK_DUMP_COL");
        if (dp) {
            char path[512];
            fprintf(stderr, "DUMPCOL ready=%d fallback_err=[%s]\n",
                    (int)ck->pack_retain_ready, ck->col_fallback_err);
            if (ck->pack_retain_ready) {
                snprintf(path, sizeof(path), "%s.t%d", dp, (int)tick);
                FILE *f = fopen(path, "wb");
                if (f) {
                    fwrite(ck->pack_retain, 1, ck->pack_retain_n, f);
                    fclose(f);
                }
            }
        }
    }

    /* No retained pack (prepare_digest fell back to hashing the section
     * from the tree): the forked hasher would hash stale bytes. */
    if (!COL_HASH_FORK || !ck->pack_retain_ready) {
        uint8_t col[TR_CK_DIGEST_LEN];
        char got[65];
        if (tr_tick_checkpoint_hash_collections(ck, col) != TR_CK_OK)
            return -1;
        col_hash_root_hex(ck->section_digest, col, got);
        if (want && strcmp(got, want) != 0) {
            fprintf(err, "FAIL tick=%d digest expected=%s actual=%s\n",
                    (int)tick, want, got);
            return -1;
        }
        return 0;
    }

    if (g_col_njobs >= COL_HASH_JOBS) {
        int oldest = -1;
        int32_t ot = 0x7fffffff;
        char got[65];
        for (i = 0; i < COL_HASH_JOBS; i++) {
            if (g_col_jobs[i].live && g_col_jobs[i].tick < ot) {
                ot = g_col_jobs[i].tick;
                oldest = i;
            }
        }
        if (oldest < 0)
            return -1;
        if (col_hash_collect_one(&g_col_jobs[oldest], got, sizeof(got)) != 0) {
            fprintf(err, "FAIL tick=%d collections-hash child\n",
                    (int)g_col_jobs[oldest].tick);
            return -1;
        }
        if (g_col_jobs[oldest].want[0] && strcmp(got, g_col_jobs[oldest].want) != 0) {
            fprintf(err, "FAIL tick=%d digest expected=%s actual=%s\n",
                    (int)g_col_jobs[oldest].tick, g_col_jobs[oldest].want, got);
            return -1;
        }
        j = &g_col_jobs[oldest];
    } else {
        for (i = 0; i < COL_HASH_JOBS; i++) {
            if (!g_col_jobs[i].live) {
                j = &g_col_jobs[i];
                break;
            }
        }
    }
    if (!j)
        return -1;
    if (pipe(p) != 0)
        return -1;
    pid = fork();
    if (pid < 0) {
        close(p[0]);
        close(p[1]);
        return -1;
    }
    if (pid == 0) {
        uint8_t d[TR_CK_DIGEST_LEN];
        close(p[0]);
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        tr_ck_sha256(ck->pack_retain, ck->pack_retain_n, d);
        if (write(p[1], d, sizeof(d)) != (ssize_t)sizeof(d))
            _exit(1);
        _exit(0);
    }
    close(p[1]);
    j->pid = pid;
    j->fd = p[0];
    j->tick = tick;
    j->live = 1;
    if (want)
        memcpy(j->want, want, 65);
    else
        j->want[0] = 0;
    memcpy(j->section_digest, ck->section_digest, sizeof(j->section_digest));
    g_col_njobs++;
    return 0;
}

/* ---- Snapshots (resume) ----------------------------------------------
 * A replay of a long tape restarts from tick 0 after every fix. With
 * snapshot_every = K and snapshot_dir = D, every K-th tick that passes its
 * checks writes the port's whole state to D/tick-N:
 *   manifest.json, sections/, store/  the checkpoint (tr_tick_sim_store),
 *                                     the same writer as dump_dir;
 *   sim.bin                           tr_tick_sim_t as bytes: everything the
 *                                     port keeps outside the checkpoint
 *                                     (client-frame and ambient-wind RNG
 *                                     streams, lighting, talkNPC, bestiary,
 *                                     per-class damage, ...);
 *   snapshot.json                     tick, tape aim, layout signature,
 *                                     tick_tape binary SHA-256, and whether
 *                                     the checkpoint's section digests
 *                                     equal the oracle's tape/tick-N
 *                                     checkpoint (recorded with
 *                                     checkpoint_every).
 * resume = D/tick-N loads the checkpoint, overlays sim.bin (pointers and
 * caches rebound from the fresh load) and replays ticks N+1 on with every
 * per-tick check. A layout mismatch refuses the snapshot: another struct
 * sizes or another tick_tape binary (a different build may write different
 * sim.bin bytes and checkpoint sections from the same sizes). The
 * integrator gate still replays from tick 0. */
static void snap_layout(char *out, size_t cap)
{
    snprintf(out, cap, "sim=%zu world=%zu player=%zu npc=%zu proj=%zu item=%zu",
             sizeof(tr_tick_sim_t), sizeof(tr_tick_world_t), sizeof(tr_tick_player_t),
             sizeof(tr_tick_npc_t), sizeof(tr_tick_projectile_t), sizeof(tr_tick_item_t));
}

static void snap_exe_sha(char hex[65])
{
    static char cached[65];
    char *buf = NULL;
    size_t n = 0;
    uint8_t d[TR_CK_DIGEST_LEN];
    if (!cached[0]) {
        if (read_all("/proc/self/exe", &buf, &n) == 0 && buf) {
            tr_ck_sha256((const uint8_t *)buf, n, d);
            tr_ck_hex32(d, cached);
        } else {
            snprintf(cached, sizeof(cached), "unknown");
        }
        free(buf);
    }
    memcpy(hex, cached, 65);
}

/* Section digests of the oracle checkpoint tape/tick-N against ck, identity
 * excluded (it names the binary). 1 equal, 0 different, -1 no checkpoint. */
static int snap_oracle_equal(const char *tape_dir, int32_t tick, const tr_tick_checkpoint_t *ck)
{
    static const char *sec_names[8] = {
        "identity", "tiles", "world_globals", "generation_globals",
        "structures", "collections", "work", "random"
    };
    char man[TR_TICK_TAPE_PATH + 64];
    char *json = NULL;
    size_t n = 0;
    int sec;
    int eq = 1;
    snprintf(man, sizeof(man), "%s/tick-%d/manifest.json", tape_dir, (int)tick);
    if (read_all(man, &json, &n) != 0 || !json)
        return -1;
    for (sec = 1; sec < 8; sec++) {
        char hex[65];
        if (json_find_string_at(json, sec_names[sec], hex, sizeof(hex)) != 0
            || strcmp(hex, ck->section_hex[sec]) != 0) {
            fprintf(stderr, "snapshot tick=%d section %s port=%s oracle=%s\n", (int)tick,
                    sec_names[sec], ck->section_hex[sec], hex);
            eq = 0;
        }
    }
    free(json);
    return eq;
}

/* The input checkpoint's identity: a snapshot is written with it (the
 * loader checks dedicated_server), not with the tape's final identity the
 * digests use. */
static tr_ck_identity_t g_in_ident;

static int snap_write(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck, tr_ck_arena_t *arena,
                      const char *dir, const char *tape_dir, int32_t tick, int32_t aim_x,
                      int32_t aim_y)
{
    char tdir[TR_TICK_TAPE_PATH + 64];
    char tmp[TR_TICK_TAPE_PATH + 64];
    char store[TR_TICK_TAPE_PATH + 128];
    char path[TR_TICK_TAPE_PATH + 128];
    char saved_store[4096];
    char layout[160];
    char exe[65];
    char err[512];
    FILE *f;
    int rc;
    int eq;

    snprintf(tdir, sizeof(tdir), "%s/tick-%d", dir, (int)tick);
    /* The manifest records the store's absolute path, so the snapshot is
     * written in place; snapshot.json, written last, marks it complete. */
    snprintf(tmp, sizeof(tmp), "%s/tick-%d", dir, (int)tick);
    {
        char cmd0[TR_TICK_TAPE_PATH + 192];
        snprintf(cmd0, sizeof(cmd0), "rm -rf '%s'", tmp);
        if (system(cmd0) != 0)
            return -1;
    }
    {
        char part[TR_TICK_TAPE_PATH + 64];
        size_t k;
        snprintf(part, sizeof(part), "%s", dir);
        for (k = 1; part[k]; k++) {
            if (part[k] == '/') {
                part[k] = 0;
                (void)mkdir(part, 0755);
                part[k] = '/';
            }
        }
    }
    if ((mkdir(dir, 0755) != 0 && errno != EEXIST) || (mkdir(tmp, 0755) != 0 && errno != EEXIST))
        return -1;
    rc = tr_tick_sim_store(sim, ck);
    if (rc != TR_TICK_OK)
        return -1;
    err[0] = 0;
    if (col_hash_drain_cmp(stderr) != 0)
        return -1;
    if (tr_tick_checkpoint_recompute_root(ck, arena, err, sizeof(err)) != TR_CK_OK)
        return -1;
    eq = snap_oracle_equal(tape_dir, tick, ck);
    snprintf(store, sizeof(store), "%s/store", tmp);
    if (write_dump_chunks(ck, store) != 0)
        return -1;
    {
        tr_ck_identity_t run_ident = ck->identity;
        uint8_t run_d0[TR_CK_DIGEST_LEN];
        char run_h0[65];
        memcpy(run_d0, ck->section_digest[0], sizeof(run_d0));
        memcpy(run_h0, ck->section_hex[0], sizeof(run_h0));
        if (g_in_ident.bytes) {
            ck->identity.bytes = g_in_ident.bytes;
            ck->identity.size = g_in_ident.size;
            tr_ck_sha256(ck->identity.bytes, ck->identity.size, ck->identity.digest);
            tr_ck_hex32(ck->identity.digest, ck->identity.digest_hex);
            memcpy(ck->section_digest[0], ck->identity.digest, TR_CK_DIGEST_LEN);
            tr_ck_hex32(ck->section_digest[0], ck->section_hex[0]);
            if (tr_tick_checkpoint_recompute_root(ck, arena, err, sizeof(err)) != TR_CK_OK)
                return -1;
        }
        memcpy(saved_store, ck->chunk_store, sizeof(saved_store));
        memcpy(ck->chunk_store, store, strlen(store) + 1);
        {
            /* The writer's encode buffers come from the arena and nothing it
             * allocates outlives the write; without the reset every
             * snapshot keeps ~400 MB and the 3 GiB arena runs out. */
            size_t arena_mark = arena->used;
            const uint8_t *sec_bytes[TR_TICK_BIN_SECTION_COUNT];
            size_t sec_size[TR_TICK_BIN_SECTION_COUNT];
            int si;
            /* write_mutated re-encodes every section into arena buffers and
             * points the sections at them; put the previous buffers back. */
            for (si = 0; si < TR_TICK_BIN_SECTION_COUNT; si++) {
                sec_bytes[si] = ck->bin_section[si].bytes;
                sec_size[si] = ck->bin_section[si].size;
            }
            rc = tr_tick_checkpoint_write_mutated(ck, tmp, arena, err, sizeof(err));
            for (si = 0; si < TR_TICK_BIN_SECTION_COUNT; si++) {
                ck->bin_section[si].bytes = sec_bytes[si];
                ck->bin_section[si].size = sec_size[si];
            }
            arena->used = arena_mark;
        }
        memcpy(ck->chunk_store, saved_store, sizeof(ck->chunk_store));
        ck->identity = run_ident;
        memcpy(ck->section_digest[0], run_d0, sizeof(run_d0));
        memcpy(ck->section_hex[0], run_h0, sizeof(run_h0));
    }
    if (rc != TR_CK_OK) {
        fprintf(stderr, "snapshot tick=%d write %s\n", (int)tick, err);
        return -1;
    }
    snprintf(path, sizeof(path), "%s/sim.bin", tmp);
    f = fopen(path, "wb");
    if (!f || fwrite(sim, sizeof(*sim), 1, f) != 1) {
        if (f)
            fclose(f);
        return -1;
    }
    fclose(f);
    /* pools.bin: the sim's side pools (tr_tick_sim_pool, flat calloc
     * blocks: pool_ptr in sim.bin is a heap address of this process), as
     * i32 id, u64 size, bytes, for every allocated pool. */
    snprintf(path, sizeof(path), "%s/pools.bin", tmp);
    f = fopen(path, "wb");
    if (!f)
        return -1;
    {
        int pi;
        for (pi = 0; pi < TR_TICK_SIM_POOL_IDS; pi++) {
            int32_t id32 = pi;
            uint64_t sz = (uint64_t)sim->pool_size[pi];
            if (!sim->pool_ptr[pi] || !sz)
                continue;
            if (fwrite(&id32, sizeof(id32), 1, f) != 1 || fwrite(&sz, sizeof(sz), 1, f) != 1
                || fwrite(sim->pool_ptr[pi], (size_t)sz, 1, f) != 1) {
                fclose(f);
                return -1;
            }
        }
    }
    fclose(f);
    snap_layout(layout, sizeof(layout));
    snap_exe_sha(exe);
    snprintf(path, sizeof(path), "%s/snapshot.json", tmp);
    f = fopen(path, "w");
    if (!f)
        return -1;
    fprintf(f, "{\"tick\":%d,\"aim_x\":%d,\"aim_y\":%d,\"layout\":\"%s\",\"tick_tape_sha256\":\"%s\","
               "\"root\":\"%s\",\"oracle_checkpoint\":\"%s\"}\n",
            (int)tick, (int)aim_x, (int)aim_y, layout, exe, ck->root_hex,
            eq == 1 ? "equal" : eq == 0 ? "DIFFERENT" : "none");
    fclose(f);
    fprintf(stderr, "snapshot tick=%d dir=%s oracle_checkpoint=%s\n", (int)tick, tdir,
            eq == 1 ? "equal" : eq == 0 ? "DIFFERENT" : "none");
    return eq == 0 ? 1 : 0;
}

/* Overlay sim.bin on a sim freshly loaded from the snapshot's checkpoint.
 * Pointer and cache fields keep the fresh values. */
static int snap_overlay(tr_tick_sim_t *sim, const char *dir, int32_t *tick, int32_t *aim_x,
                        int32_t *aim_y)
{
    char path[TR_TICK_TAPE_PATH + 128];
    char *json = NULL;
    size_t n = 0;
    char layout[160];
    char want[160];
    char exe[65];
    char their[65];
    long v;
    tr_tick_sim_t *fresh;
    FILE *f;

    snprintf(path, sizeof(path), "%s/snapshot.json", dir);
    if (read_all(path, &json, &n) != 0 || !json) {
        fprintf(stderr, "resume: no %s\n", path);
        return -1;
    }
    snap_layout(want, sizeof(want));
    if (json_find_string_at(json, "layout", layout, sizeof(layout)) != 0
        || strcmp(layout, want) != 0) {
        fprintf(stderr, "resume: snapshot layout '%s' != this binary '%s'\n", layout, want);
        free(json);
        return -1;
    }
    if (json_find_number_at(json, "tick", &v) != 0) {
        free(json);
        return -1;
    }
    *tick = (int32_t)v;
    if (json_find_number_at(json, "aim_x", &v) == 0)
        *aim_x = (int32_t)v;
    if (json_find_number_at(json, "aim_y", &v) == 0)
        *aim_y = (int32_t)v;
    snap_exe_sha(exe);
    if (json_find_string_at(json, "tick_tape_sha256", their, sizeof(their)) == 0
        && strcmp(their, exe) != 0) {
        /* Refuse, not warn: sim.bin's bytes are this snapshot's whole state
         * outside the checkpoint, so a set written by another tick_tape is
         * another code's replay even with equal struct sizes. run-sweep's
         * refresh path (grep below) rebuilds the set with this binary. */
        fprintf(stderr, "resume: snapshot by tick_tape %.12s, this is %.12s\n", their, exe);
        free(json);
        return -1;
    }
    if (strstr(json, "\"oracle_checkpoint\":\"equal\"") == NULL)
        fprintf(stderr, "WARNING resume: snapshot tick %d was not checked against an oracle "
                        "checkpoint (record with checkpoint_every)\n", (int)*tick);
    free(json);
    fresh = (tr_tick_sim_t *)malloc(sizeof(*fresh));
    if (!fresh)
        return -1;
    memcpy(fresh, sim, sizeof(*sim));
    snprintf(path, sizeof(path), "%s/sim.bin", dir);
    f = fopen(path, "rb");
    if (!f || fread(sim, sizeof(*sim), 1, f) != 1) {
        if (f)
            fclose(f);
        memcpy(sim, fresh, sizeof(*sim));
        free(fresh);
        fprintf(stderr, "resume: bad %s\n", path);
        return -1;
    }
    fclose(f);
    /* Side pools: the fresh load's blocks are replaced by the snapshot's
     * (pools.bin); sim.bin's pool_ptr values are another process's. */
    {
        int pi;
        int32_t id32;
        uint64_t sz;
        for (pi = 0; pi < TR_TICK_SIM_POOL_IDS; pi++) {
            free(fresh->pool_ptr[pi]);
            sim->pool_ptr[pi] = NULL;
            sim->pool_size[pi] = 0;
        }
        snprintf(path, sizeof(path), "%s/pools.bin", dir);
        f = fopen(path, "rb");
        if (!f) {
            fprintf(stderr, "resume: no %s (snapshot from a tick_tape without pools.bin)\n", path);
            free(fresh);
            return -1;
        }
        while (fread(&id32, sizeof(id32), 1, f) == 1) {
            void *blk;
            if (fread(&sz, sizeof(sz), 1, f) != 1 || id32 < 0 || id32 >= TR_TICK_SIM_POOL_IDS || sz == 0
                || !(blk = tr_tick_sim_pool(sim, id32, (size_t)sz)) || fread(blk, (size_t)sz, 1, f) != 1) {
                fclose(f);
                fprintf(stderr, "resume: bad %s\n", path);
                free(fresh);
                return -1;
            }
        }
        fclose(f);
    }
    sim->ck = fresh->ck;
    fprintf(stderr, "DBG snap_overlay fresh->ck=%p world_owned=%d\n", (void *)fresh->ck,
            fresh->ck ? fresh->ck->world_owned : -1);
    memcpy(sim->world_bind_fp, fresh->world_bind_fp, sizeof(sim->world_bind_fp));
    sim->par_for = fresh->par_for;
    sim->par_ud = fresh->par_ud;
#define SNAP_RNG(fld)                                   \
    do {                                                \
        sim->fld.calls = fresh->fld.calls;              \
        sim->fld.call_cap = fresh->fld.call_cap;        \
        sim->fld.blocks = fresh->fld.blocks;            \
        sim->fld.block_cap = fresh->fld.block_cap;      \
        sim->fld.verify = fresh->fld.verify;            \
    } while (0)
    SNAP_RNG(main_rand);
    SNAP_RNG(gen_rand);
    SNAP_RNG(client.cosmetic);
    SNAP_RNG(client.anim);
    SNAP_RNG(client.wind);
    SNAP_RNG(ambient_wind_rand);
#undef SNAP_RNG
    sim->light.log = fresh->light.log;
    sim->scene_cache = fresh->scene_cache;
    sim->scene_cache.valid = 0;
    memcpy(sim->pack_fp_player, fresh->pack_fp_player, sizeof(sim->pack_fp_player));
    memcpy(sim->pack_fp_npc, fresh->pack_fp_npc, sizeof(sim->pack_fp_npc));
    memcpy(sim->pack_fp_proj, fresh->pack_fp_proj, sizeof(sim->pack_fp_proj));
    memcpy(sim->pack_fp_item, fresh->pack_fp_item, sizeof(sim->pack_fp_item));
    sim->pack_fp_ready = fresh->pack_fp_ready;
    sim->world_proj_id_fp = fresh->world_proj_id_fp;
    sim->world_proj_id_fp_ready = fresh->world_proj_id_fp_ready;
    sim->store_epoch = fresh->store_epoch;
    free(fresh);
    return 0;
}

/* One tick of an RNG call trace: tick, call index, op, args, result
 * (NextDouble as the double's bits), C# source line. */
static void dump_rng_calls(FILE *out, int32_t tick, const tr_rng_call_t *calls,
                           uint64_t count, int overflow)
{
    static const char *const ops[7] = {
        "?", "Next", "Next1", "Next2", "NextDouble", "NextBytes", "Peek"
    };
    uint64_t ci;
    if (count > (uint64_t)TR_TICK_DRAW_CAP)
        count = (uint64_t)TR_TICK_DRAW_CAP;
    for (ci = 0; ci < count; ci++) {
        const tr_rng_call_t *c = &calls[ci];
        if (c->op == TR_RNG_OP_NEXT_DOUBLE)
            fprintf(out, "%d\t%" PRIu64 "\tNextDouble\t0\t0\t%016" PRIx64 "\t%u\n",
                    (int)tick, ci, c->result_bits, c->site);
        else
            fprintf(out, "%d\t%" PRIu64 "\t%s\t%d\t%d\t%d\t%u\n", (int)tick, ci,
                    c->op < 7 ? ops[c->op] : "?", c->arg0, c->arg1, c->result_i32, c->site);
    }
    if (overflow)
        fprintf(out, "%d\toverflow\n", (int)tick);
}

static void describe_action(const tr_tick_action_t *a, char *out, size_t cap)
{
    static const char *const names[14] = {
        "left", "right", "up", "down", "jump", "use", "interact", "grapple",
        "quickheal", "quickmana", "quickbuff", "throw", "mount", "torch"
    };
    const uint8_t keys[14] = {
        a->left, a->right, a->up, a->down, a->jump, a->use, a->interact, a->grapple,
        a->quickheal, a->quickmana, a->quickbuff, a->throw_key, a->mount, a->torch
    };
    size_t o = 0;
    int i;
    out[0] = 0;
    for (i = 0; i < 14; i++) {
        if (keys[i])
            o += (size_t)snprintf(out + o, cap - o, "%s%s", o ? "+" : "", names[i]);
    }
    for (i = 0; i < 10; i++) {
        if (a->hotbar[i])
            o += (size_t)snprintf(out + o, cap - o, "%shotbar%d", o ? "+" : "", i + 1);
    }
    if (a->aim_npc1)
        o += (size_t)snprintf(out + o, cap - o, " mouse npc%d", (int)a->aim_npc1 - 1);
    else
        o += (size_t)snprintf(out + o, cap - o, " mouse %d,%d", (int)a->mouse_x, (int)a->mouse_y);
    snprintf(out + o, cap - o, "%s%s item %d",
             a->mouse_left ? " L" : "", a->mouse_right ? " R" : "", (int)a->selected_item);
}

static int same_action(const tr_tick_action_t *a, const tr_tick_action_t *b)
{
    return a->left == b->left && a->right == b->right && a->up == b->up && a->down == b->down
        && a->jump == b->jump && a->use == b->use && a->interact == b->interact
        && a->grapple == b->grapple && a->quickheal == b->quickheal
        && a->quickmana == b->quickmana && a->quickbuff == b->quickbuff
        && a->throw_key == b->throw_key && a->mount == b->mount && a->torch == b->torch
        && a->mouse_left == b->mouse_left
        && a->mouse_right == b->mouse_right && a->mouse_x == b->mouse_x
        && a->mouse_y == b->mouse_y && a->aim_npc1 == b->aim_npc1
        && a->selected_item == b->selected_item
        && memcmp(a->hotbar, b->hotbar, sizeof(a->hotbar)) == 0;
}

/* Seconds tick_tape spent in store and prepare for the state log
 * (statelog.json store_ms and prepare_ms; capture is encode_ms). */
static double g_slog_store_s;
static double g_slog_prepare_s;

/* Store the sim into ck, splice collections, append one state-log tick. */
static int statelog_tick(tr_tick_statelog_t *log, tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                         tr_ck_arena_t *arena, int32_t tick, int64_t draws)
{
    char err[512];
    double t0 = wall_seconds();
    double t1;
    int rc = tr_tick_sim_store(sim, ck);
    t1 = wall_seconds();
    g_slog_store_s += t1 - t0;
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "FAIL tick=%d statelog store rc=%d %s\n", (int)tick, rc, sim->err);
        return -1;
    }
    err[0] = 0;
    rc = tr_tick_statelog_prepare(log, ck, arena, err, sizeof(err));
    g_slog_prepare_s += wall_seconds() - t1;
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL tick=%d statelog digest rc=%d %s\n", (int)tick, rc, err);
        return -1;
    }
    err[0] = 0;
    if (tr_tick_statelog_capture(log, ck, tick, draws, tr_rng_state_digest(&sim->main_rand),
                                 err, sizeof(err)) != 0) {
        fprintf(stderr, "FAIL tick=%d statelog %s\n", (int)tick, err);
        return -1;
    }
    return 0;
}

/* statelog_threads = 0: see the config field. */
static int statelog_threads_auto(int set)
{
    long cpus;
    double load[1] = { 0.0 };
    int n;
    if (set > 0)
        return set;
    /* LUMINITE_SLOT: under slot.sh (tape-replay.sh sets it). LUMINITE_BATCH:
     * a --batch or --serve child (main sets it before forking): the machine
     * is already full of replay jobs. The log is the same for any N. */
    if (getenv("LUMINITE_SLOT") || getenv("LUMINITE_BATCH"))
        return 2;
    cpus = sysconf(_SC_NPROCESSORS_ONLN);
    if (cpus < 1)
        cpus = 1;
    if (getloadavg(load, 1) != 1)
        load[0] = 0.0;
    n = (int)((double)cpus - load[0]);
    if (n > 16)
        n = 16;
    if (n < 1)
        n = 1;
    return n;
}

/* --batch LIST: a fork server. The parent creates one shared memory file
 * the size of the load arena; each line forks a child that maps it
 * (MAP_POPULATE: the pages, once faulted by an earlier child, map in one
 * pass instead of a zero-fill fault per 4 KB page) and runs one replay with
 * fresh process state (every module static starts as in a new process),
 * then re-zeroes the arena bytes it used and exits (a coverage build dumps
 * its gcda files to that child's GCOV_PREFIX). A line is
 * "GCOV_PREFIX<TAB>arg<TAB>arg..." (an empty prefix leaves it unset).
 * Output per run sits between "BATCH-BEGIN <n>" and "BATCH-END <rc> <n>"
 * (stderr joins stdout). */
static void *g_prealloc_arena;
static tr_ck_arena_t *g_tape_arena_ref;
static size_t g_arena_high;

static void tape_free_mem(void *m)
{
    if (m && m == g_prealloc_arena) {
        if (g_tape_arena_ref && g_tape_arena_ref->high > g_arena_high)
            g_arena_high = g_tape_arena_ref->high;
        return;
    }
    free(m);
}

static void tape_free_sim(tr_tick_sim_t *s)
{
    if (s)
        tr_tick_sim_free_pools(s);
    free(s);
}


/* ---- fork server (TICK_TAPE_SERVER=1, tick_tape --client) ---------------
 * A check replays the same run again and again; loading its input (the
 * checkpoint decode, about 1.5 s of a 1200-tick replay) is the same every
 * time. "tick_tape --serve SOCK ARGS" loads once, up to the end of setup,
 * then listens on the unix socket SOCK; each request forks a child that
 * takes the request's run keys (RUN_KEYS below), the client's stdout and
 * stderr, and runs the tape from the loaded state. "tick_tape --client ARGS"
 * splits ARGS into the load part (the server's identity, hashed with this
 * binary's path and mtime into the socket name) and the run keys, starts a
 * server when none listens, and returns the child's exit status. A server
 * exits after SERVE_IDLE_S idle seconds or when its binary changes. */
#define SERVE_IDLE_S 600
#define SERVE_MAX 8          /* live servers per user; the least recently used one goes */
#define SERVE_MIN_FREE_KB (16L << 20) /* no new server below 16 GB MemAvailable */
static const char *g_serve_path;
static void rm_rf(const char *path);
/* The server's load-phase output (memfd), replayed to every request. */
static int g_serve_pre_fd = -1;
static int g_serve_log_fd = -1;
static const char *const RUN_KEYS[] = { "statelog", "statelog_from", "statelog_state", "statelog_base",
                                        "statelog_threads", "ticks",
                                        "keep_going", "rng_trace", "rng_trace_gen", "light_log",
                                        "draw_trace", "snap_every", "dbg_fail_draw", NULL };

static int is_run_key(const char *kv)
{
    int i;
    for (i = 0; RUN_KEYS[i]; i++) {
        size_t n = strlen(RUN_KEYS[i]);
        if (strncmp(kv, RUN_KEYS[i], n) == 0 && kv[n] == '=')
            return 1;
    }
    return 0;
}

static int send_fds(int sock, const char *buf, size_t n, int fd1, int fd2)
{
    struct msghdr m;
    struct iovec iov;
    char cbuf[CMSG_SPACE(2 * sizeof(int))];
    struct cmsghdr *c;
    int fds[2];
    memset(&m, 0, sizeof(m));
    memset(cbuf, 0, sizeof(cbuf));
    iov.iov_base = (void *)buf;
    iov.iov_len = n;
    m.msg_iov = &iov;
    m.msg_iovlen = 1;
    m.msg_control = cbuf;
    m.msg_controllen = sizeof(cbuf);
    c = CMSG_FIRSTHDR(&m);
    c->cmsg_level = SOL_SOCKET;
    c->cmsg_type = SCM_RIGHTS;
    c->cmsg_len = CMSG_LEN(2 * sizeof(int));
    fds[0] = fd1;
    fds[1] = fd2;
    memcpy(CMSG_DATA(c), fds, sizeof(fds));
    return sendmsg(sock, &m, 0) == (ssize_t)n ? 0 : -1;
}

/* One request: NUL-separated "key=value" run keys; fds[0..1] stdout/err. */
static ssize_t recv_fds(int sock, char *buf, size_t cap, int *fds)
{
    struct msghdr m;
    struct iovec iov;
    char cbuf[CMSG_SPACE(2 * sizeof(int))];
    struct cmsghdr *c;
    ssize_t n;
    memset(&m, 0, sizeof(m));
    iov.iov_base = buf;
    iov.iov_len = cap;
    m.msg_iov = &iov;
    m.msg_iovlen = 1;
    m.msg_control = cbuf;
    m.msg_controllen = sizeof(cbuf);
    n = recvmsg(sock, &m, 0);
    fds[0] = fds[1] = -1;
    for (c = CMSG_FIRSTHDR(&m); c; c = CMSG_NXTHDR(&m, c))
        if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS
            && c->cmsg_len == CMSG_LEN(2 * sizeof(int)))
            memcpy(fds, CMSG_DATA(c), 2 * sizeof(int));
    return n;
}

static char *g_serve_pre;
static size_t g_serve_npre;

static time_t self_mtime(void)
{
    struct stat st;
    return stat("/proc/self/exe", &st) == 0 ? st.st_mtime : 0;
}

/* statelog_base: the server's base capture, done once, lazily, before the
 * first request that wants a state log with statelog_base=1. */
static int (*g_base_capture)(void);
static int g_base_done;

/* The server blocks in poll instead of stepping 200 ms: a request child's
 * SIGCHLD writes a byte here, and the loop polls the pipe beside the
 * listening socket, so an exiting child is reaped (and its exit code sent
 * to the client) the moment it exits. */
static int g_serve_wake[2] = { -1, -1 };

static void serve_wake_sig(int sig)
{
    ssize_t wr;
    (void)sig;
    if (g_serve_wake[1] >= 0)
        wr = write(g_serve_wake[1], "c", 1);
    (void)wr;
}

/* The server loop. Returns only in a request's child, with the request's
 * run keys applied to cfg (0), or -1 on a setup error in the server. */
static int serve_loop(tape_cfg *cfg)
{
    struct sockaddr_un sa;
    int ls;
    time_t mt = self_mtime(), last = time(NULL);
    struct {
        pid_t pid;
        int conn;
    } kids[64];
    int nkids = 0;
    ls = socket(AF_UNIX, SOCK_STREAM, 0);
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    if (strlen(g_serve_path) >= sizeof(sa.sun_path)) {
        fprintf(stderr, "serve: socket path too long\n");
        return -1;
    }
    memcpy(sa.sun_path, g_serve_path, strlen(g_serve_path) + 1);
    unlink(g_serve_path);
    if (ls < 0 || bind(ls, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(ls, 16) != 0) {
        fprintf(stderr, "serve: cannot listen on %s: %s\n", g_serve_path, strerror(errno));
        return -1;
    }
    signal(SIGPIPE, SIG_IGN);
    {
        char pp[4200];
        FILE *pf2;
        snprintf(pp, sizeof(pp), "%s.pid", g_serve_path);
        pf2 = fopen(pp, "w");
        if (pf2) {
            fprintf(pf2, "%d\n", (int)getpid());
            fclose(pf2);
        }
    }
    {
        /* The load-phase lines (AUX, warnings) go to each request. */
        static char *pre;
        static size_t npre;
        fflush(stdout);
        fflush(stderr);
        if (g_serve_pre_fd >= 0) {
            off_t len = lseek(g_serve_pre_fd, 0, SEEK_END);
            if (len > 0) {
                pre = malloc((size_t)len);
                if (pre && pread(g_serve_pre_fd, pre, (size_t)len, 0) == len)
                    npre = (size_t)len;
            }
            if (g_serve_log_fd >= 0) {
                dup2(g_serve_log_fd, 1);
                dup2(g_serve_log_fd, 2);
            }
        }
        g_serve_pre = pre;
        g_serve_npre = npre;
    }
    {
        struct sigaction chld;
        memset(&chld, 0, sizeof(chld));
        chld.sa_handler = serve_wake_sig;
        sigemptyset(&chld.sa_mask);
        sigaction(SIGCHLD, &chld, NULL);
        if (pipe(g_serve_wake) != 0)
            g_serve_wake[0] = g_serve_wake[1] = -1;
    }
    for (;;) {
        struct pollfd pf[2];
        int i, npf = 1, to;
        pf[0].fd = ls;
        pf[0].events = POLLIN;
        if (g_serve_wake[0] >= 0) {
            pf[1].fd = g_serve_wake[0];
            pf[1].events = POLLIN;
            npf = 2;
        }
        if (nkids == 0 || npf == 1) {
            /* Idle (any), or live children with no wake pipe: wake for the
             * idle exit check / the 200 ms reap sweep. With live children
             * and the pipe, block: their SIGCHLD wakes us. */
            long rem = (long)SERVE_IDLE_S - (time(NULL) - last);
            to = rem < 0 ? 0 : (int)(rem * 1000);
            if (nkids > 0 && g_serve_wake[0] < 0)
                to = 200;
        }
        (void)poll(pf, (nfds_t)npf, to);
        if (npf == 2 && (pf[1].revents & POLLIN)) {
            /* Drain the wake pipe (one byte per SIGCHLD), then the reap
             * sweep below collects exactly the children that exited. */
            char w[64];
            ssize_t rd;
            do
                rd = read(g_serve_wake[0], w, sizeof(w));
            while (rd == (ssize_t)sizeof(w));
        }
        for (i = 0; i < nkids; i++) {
            int st = 0;
            pid_t r = waitpid(kids[i].pid, &st, WNOHANG);
            if (r == kids[i].pid) {
                int32_t code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
                ssize_t wr = write(kids[i].conn, &code, sizeof(code));
                (void)wr;
                close(kids[i].conn);
                kids[i] = kids[--nkids];
                i--;
                last = time(NULL);
            }
        }
        if (pf[0].revents & POLLIN) {
            static char buf[65536];
            int fds[2];
            int conn = accept(ls, NULL, NULL);
            ssize_t n;
            pid_t pid;
            if (conn < 0)
                continue;
            n = recv_fds(conn, buf, sizeof(buf) - 1, fds);
            if (n < 0 || fds[0] < 0 || nkids >= 64) {
                close(conn);
                continue;
            }
            buf[n] = 0;
            (void)utimensat(AT_FDCWD, g_serve_path, NULL, 0); /* LRU stamp */
            if (g_base_capture && !g_base_done) {
                int want_base = 0, want_log = 0;
                char *q2;
                for (q2 = buf; q2 < buf + n && *q2; q2 += strlen(q2) + 1) {
                    if (strcmp(q2, "statelog_base=1") == 0)
                        want_base = 1;
                    else if (strncmp(q2, "statelog=", 9) == 0)
                        want_log = 1;
                }
                if (want_base && want_log) {
                    g_base_done = 1;
                    if (g_base_capture() != 0)
                        fprintf(stderr, "serve: base capture failed; requests log in full\n");
                }
            }
            pid = fork();
            if (pid == 0) {
                char *q = buf;
                close(ls);
                close(conn);
                close(g_serve_wake[0]);
                close(g_serve_wake[1]);
                /* The numbers are now free: a later popen here (statelog,
                 * events, rng) can reuse them, and this child keeps the
                 * serve's SIGCHLD handler, whose write(fd, "c", 1) would
                 * splice a byte into that pipe's stream mid-record. */
                g_serve_wake[0] = -1;
                g_serve_wake[1] = -1;
                signal(SIGCHLD, SIG_DFL);
                dup2(fds[0], 1);
                dup2(fds[1], 2);
                close(fds[0]);
                close(fds[1]);
                signal(SIGPIPE, SIG_DFL);
                if (g_serve_npre) {
                    ssize_t wr = write(1, g_serve_pre, g_serve_npre);
                    (void)wr;
                }
                while (q < buf + n && *q) {
                    char *eq = strchr(q, '=');
                    size_t ln = strlen(q);
                    if (eq) {
                        *eq = 0;
                        if (set_key(cfg, q, eq + 1, stderr) != TR_TICK_TAPE_OK)
                            exit(TR_TICK_TAPE_CONFIG);
                    }
                    q += ln + 1;
                }
                return 0;
            }
            close(fds[0]);
            close(fds[1]);
            if (pid < 0) {
                int32_t code = TR_TICK_TAPE_FAIL;
                ssize_t wr = write(conn, &code, sizeof(code));
                (void)wr;
                close(conn);
                continue;
            }
            kids[nkids].pid = pid;
            kids[nkids].conn = conn;
            nkids++;
            last = time(NULL);
        }
        if (nkids == 0 && (time(NULL) - last > SERVE_IDLE_S || self_mtime() != mt)) {
            char pp[4200];
            unlink(g_serve_path);
            snprintf(pp, sizeof(pp), "%s.pid", g_serve_path);
            unlink(pp);
            snprintf(pp, sizeof(pp), "%s.base", g_serve_path);
            rm_rf(pp);
            exit(0);
        }
    }
}

static long mem_available_kb(void)
{
    FILE *f = fopen("/proc/meminfo", "r");
    char line[256];
    long v = 1L << 40;
    if (!f)
        return v;
    while (fgets(line, sizeof(line), f))
        if (sscanf(line, "MemAvailable: %ld kB", &v) == 1)
            break;
    fclose(f);
    return v;
}

static void rm_rf(const char *path)
{
    char cmd[4400];
    int r;
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
    r = system(cmd);
    (void)r;
}

/* At SERVE_MAX live servers, stop the least recently used one (socket
 * mtime, stamped per request). */
static void serve_evict(const char *dir)
{
    char cmd[512];
    FILE *p;
    char path[4096];
    int live = 0;
    pid_t lru_pid = 0;
    time_t lru_t = 0;
    snprintf(cmd, sizeof(cmd), "ls '%s' 2>/dev/null | grep '\\.sock\\.pid$'", dir);
    p = popen(cmd, "r");
    if (!p)
        return;
    while (fgets(path, sizeof(path), p)) {
        char full[4400], sock[4400];
        FILE *f;
        int pid = 0;
        struct stat st;
        size_t n = strlen(path);
        while (n && path[n - 1] == '\n')
            path[--n] = 0;
        snprintf(full, sizeof(full), "%s/%s", dir, path);
        f = fopen(full, "r");
        if (!f || fscanf(f, "%d", &pid) != 1 || pid <= 0 || kill(pid, 0) != 0) {
            if (f)
                fclose(f);
            unlink(full);
            continue;
        }
        fclose(f);
        live++;
        snprintf(sock, sizeof(sock), "%.*s", (int)(strlen(full) - 4), full);
        if (stat(sock, &st) == 0 && (lru_pid == 0 || st.st_mtime < lru_t)) {
            lru_t = st.st_mtime;
            lru_pid = pid;
        }
    }
    pclose(p);
    if (live >= SERVE_MAX && lru_pid > 0)
        kill(lru_pid, SIGTERM);
}

static uint64_t fnv64(uint64_t h, const char *s)
{
    for (; *s; s++) {
        h ^= (uint8_t)*s;
        h *= 1099511628211ull;
    }
    return h * 1099511628211ull;
}

/* tick_tape --client ARGS: run ARGS through a fork server (started on
 * demand). Falls back to running here when no server can be reached. */
static int tape_main(int argc, char **argv);
static int client_main(int argc, char **argv)
{
    char *srv[256];
    int ns = 0;
    char req[65536];
    size_t rn = 0;
    char dir[96], path[160], self[4096];
    uint64_t h = 14695981039346656037ull;
    struct stat st;
    struct sockaddr_un sa;
    int i, sock = -1, tries;
    ssize_t sl = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (sl <= 0)
        return tape_main(argc, argv);
    self[sl] = 0;
    srv[ns++] = argv[0];
    for (i = 1; i < argc && ns < 250; i++) {
        if (strcmp(argv[i], "--set") == 0 && i + 1 < argc && is_run_key(argv[i + 1])) {
            size_t ln = strlen(argv[i + 1]) + 1;
            if (rn + ln >= sizeof(req))
                return tape_main(argc, argv);
            memcpy(req + rn, argv[i + 1], ln);
            rn += ln;
            i++;
            continue;
        }
        srv[ns++] = argv[i];
    }
    srv[ns] = NULL;
    h = fnv64(h, self);
    if (stat(self, &st) == 0) {
        char mt[64];
        snprintf(mt, sizeof(mt), "%lld.%ld", (long long)st.st_mtim.tv_sec, (long)st.st_mtim.tv_nsec);
        h = fnv64(h, mt);
    }
    for (i = 1; i < ns; i++)
        h = fnv64(h, srv[i]);
    if (getenv("TICK_VERIFY_CACHE"))
        h = fnv64(h, getenv("TICK_VERIFY_CACHE"));
    snprintf(dir, sizeof(dir), "/tmp/tick-tape-srv-%u", (unsigned)getuid());
    (void)mkdir(dir, 0700);
    snprintf(path, sizeof(path), "%s/%016llx.sock", dir, (unsigned long long)h);
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof(sa.sun_path))
        return tape_main(argc, argv);
    memcpy(sa.sun_path, path, strlen(path) + 1);
    /* Growing backoff: poll at 1 ms while the server starts, then back off
       to 25 ms; the total cap stays ~30 s (1 s at 1 ms, 2 s at 5 ms, then
       25 ms to the end of 2600 tries).  The old loop waited a fixed 25 ms
       per try, adding ~12 ms of average latency after the server began
       listening. */
    for (tries = 0; tries < 2600; tries++) {
        long us = tries < 1000 ? 1000 : (tries < 1400 ? 5000 : 25000);
        sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock >= 0 && connect(sock, (struct sockaddr *)&sa, sizeof(sa)) == 0)
            break;
        if (sock >= 0)
            close(sock);
        sock = -1;
        if (tries == 0) {
            /* Start a server: a detached child exec'ing --serve. */
            pid_t pid;
            if (mem_available_kb() < SERVE_MIN_FREE_KB) {
                fprintf(stderr, "tick_tape --client: under 16 GB MemAvailable, running here\n");
                return tape_main(argc, argv);
            }
            serve_evict(dir);
            pid = fork();
            if (pid == 0) {
                char *a[260];
                int k = 0, j, fd;
                char log[200];
                setsid();
                snprintf(log, sizeof(log), "%s/%016llx.log", dir, (unsigned long long)h);
                fd = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0600);
                if (fd >= 0) {
                    dup2(fd, 1);
                    dup2(fd, 2);
                    close(fd);
                }
                fd = open("/dev/null", O_RDONLY);
                if (fd >= 0) {
                    dup2(fd, 0);
                    close(fd);
                }
                if (fork() != 0)
                    _exit(0);
                a[k++] = self;
                a[k++] = (char *)"--serve";
                a[k++] = path;
                for (j = 1; j < ns; j++)
                    a[k++] = srv[j];
                a[k] = NULL;
                execv(self, a);
                _exit(127);
            }
            if (pid > 0)
                (void)waitpid(pid, NULL, 0);
        }
        {
            struct timespec ts = { 0, us * 1000 };
            nanosleep(&ts, NULL);
        }
    }
    if (sock < 0) {
        fprintf(stderr, "tick_tape --client: no server at %s, running here\n", path);
        return tape_main(argc, argv);
    }
    if (rn == 0)
        req[rn++] = 0;
    if (send_fds(sock, req, rn, 1, 2) != 0) {
        close(sock);
        return tape_main(argc, argv);
    }
    {
        int32_t code = TR_TICK_TAPE_FAIL;
        ssize_t got = read(sock, &code, sizeof(code));
        close(sock);
        if (got != (ssize_t)sizeof(code))
            return TR_TICK_TAPE_FAIL;
        return code;
    }
}

static tr_tick_sim_t *gb_sim;
static tr_tick_checkpoint_t *gb_ck;
static tr_ck_arena_t *gb_arena;
static tr_tick_statelog_t **gb_slog;
static int32_t gb_tick;
static uint64_t *gb_draws_origin;
static const char *gb_dir;

static int base_capture(void)
{
    char err[512];
    tr_tick_statelog_t *log;
    err[0] = 0;
    log = tr_tick_statelog_open(gb_dir, gb_ck, err, sizeof(err));
    if (!log) {
        fprintf(stderr, "statelog base open %s\n", err);
        return -1;
    }
    tr_tick_statelog_set_threads(log, statelog_threads_auto(0));
    gb_sim->par_for = tr_tick_statelog_par_for;
    gb_sim->par_ud = log;
    *gb_draws_origin = gb_sim->main_rand.draw_count;
    if (statelog_tick(log, gb_sim, gb_ck, gb_arena, gb_tick, 0) != 0
        || tr_tick_statelog_detach(log) != 0) {
        gb_sim->par_for = NULL;
        gb_sim->par_ud = NULL;
        return -1;
    }
    *gb_slog = log;
    return 0;
}

/* ---- pass-1 COW snapshots (snap_every) ----------------------------------
 * A check that fails at tick F replays the 0..F prefix again with the state
 * log (pass 2). With snap_every = K, a replay inside the fork server forks
 * a frozen COW child every K ticks: the child is the whole process state
 * after that tick. On a failure the replay prints
 *   AUX serve_snap tick=<T> pid=<P>
 * for the newest child and exits; pass 2 connects with tick_tape --resume
 * and the child continues the tape from tick T + 1 with the request's keys
 * (the state log opens there, rebased), so the prefix is never simulated
 * twice. A child waits SNAP_TIMEOUT_S, then dies. */
#define SNAP_TIMEOUT_S 300

/* The frozen state dies unlinked: the alarm (no resume came) and the
 * parent's ring trim both remove the socket. */
static char g_snap_path[128];

/* The resumed child holds its resume connection here: the exit code goes
 * back over it when the run ends (resume_main blocks on that read; closing
 * early would read as an immediate EOF, i.e. a FAIL before the resumed
 * run even started). */
static int g_snap_conn = -1;

static void snap_resume_code(int32_t code)
{
    if (g_snap_conn < 0)
        return;
    if (write(g_snap_conn, &code, sizeof(code)) != (ssize_t)sizeof(code))
        (void)code;
    close(g_snap_conn);
    g_snap_conn = -1;
}

static void snap_alarm(int sig)
{
    (void)sig;
    unlink(g_snap_path);
    _exit(0);
}

/* The parent's side: a killed child cannot unlink its own socket. */
static void snap_unlink_sock(pid_t pid)
{
    char path[128];
    snprintf(path, sizeof(path), "/tmp/tick-tape-snap-%u/%d.sock",
             (unsigned)getuid(), (int)pid);
    unlink(path);
}

/* Called in the child right after fork, at the top of tick loop iteration t
 * (the state is the one after tick_number t). Blocks on the resume socket;
 * only a resume returns, into the loop at tick t + 1. */
static void snap_child_serve(int32_t t, tape_cfg *cfg, tr_tick_sim_t *sim,
                             tr_tick_checkpoint_t *ck, tr_ck_arena_t *arena,
                             const tape_meta *meta, int32_t *run_ticks,
                             tr_tick_statelog_t **slog, uint64_t *origin,
                             FILE **rng_out, FILE **rng_gen_out)
{
    char dir[64], path[128], note[9216], buf[65536];
    struct sockaddr_un sa;
    int ls, conn, fds[2];
    ssize_t n;
    char *q;
    snprintf(dir, sizeof(dir), "/tmp/tick-tape-snap-%u", (unsigned)getuid());
    if (mkdir(dir, 0700) != 0 && errno != EEXIST)
        _exit(TR_TICK_TAPE_FAIL);
    snprintf(path, sizeof(path), "%s/%d.sock", dir, (int)getpid());
    ls = socket(AF_UNIX, SOCK_STREAM, 0);
    if (ls < 0)
        _exit(TR_TICK_TAPE_FAIL);
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path, strlen(path) + 1);
    unlink(path);
    if (bind(ls, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(ls, 4) != 0)
        _exit(TR_TICK_TAPE_FAIL);
    memcpy(g_snap_path, path, strlen(path) + 1);
    signal(SIGALRM, snap_alarm);
    alarm(SNAP_TIMEOUT_S);
    conn = accept(ls, NULL, NULL);
    if (conn < 0)
        _exit(TR_TICK_TAPE_OK);
    alarm(0);
    close(ls);
    unlink(path);
    n = recv_fds(conn, buf, sizeof(buf) - 1, fds);
    g_snap_conn = conn; /* held until the run ends: snap_resume_code */
    if (n < 0 || fds[0] < 0)
        _exit(TR_TICK_TAPE_FAIL);
    buf[n] = 0;
    dup2(fds[0], 1);
    dup2(fds[1], 2);
    close(fds[0]);
    close(fds[1]);
    for (q = buf; q < buf + n && *q; q += strlen(q) + 1) {
        char *eq = strchr(q, '=');
        size_t ln = strlen(q);
        if (eq) {
            *eq = 0;
            /* ticks: the cut for the resumed run (the loop bound). */
            if (strcmp(q, "ticks") == 0) {
                long v = strtol(eq + 1, NULL, 10);
                if (v > t && v < *run_ticks)
                    *run_ticks = (int32_t)v;
            } else if (set_key(cfg, q, eq + 1, stderr) != TR_TICK_TAPE_OK) {
                _exit(TR_TICK_TAPE_CONFIG);
            }
        }
        q += ln; /* the for's + 1 crosses the NUL */
    }
    cfg->snap_every = 0; /* the resumed run does not re-snapshot */
    if (cfg->statelog_dir[0] && !*slog) {
        /* Lazy state-log open at the resume tick: a full capture of the
         * frozen state, draws rebased, then the per-tick gate from t + 1. */
        char err[512];
        err[0] = 0;
        if (mkdir(cfg->statelog_dir, 0755) != 0 && errno != EEXIST) {
            fprintf(stderr, "FAIL statelog dir %s\n", cfg->statelog_dir);
            _exit(TR_TICK_TAPE_FAIL);
        }
        *slog = tr_tick_statelog_open(cfg->statelog_dir, ck, err, sizeof(err));
        if (!*slog) {
            fprintf(stderr, "FAIL statelog open %s\n", err);
            _exit(TR_TICK_TAPE_FAIL);
        }
        tr_tick_statelog_set_threads(*slog, statelog_threads_auto(cfg->statelog_threads));
        sim->par_for = tr_tick_statelog_par_for;
        sim->par_ud = *slog;
        snprintf(note, sizeof(note), "input=%s tape=%s ticks=%d player_update=%s",
                 meta->input, meta->action_tape, (int)*run_ticks,
                 cfg->full_update ? "full" : "abort");
        tr_tick_statelog_text(*slog, t, "tape", note);
        *origin = 0; /* draws stay absolute in the log, like the oracle's */
        cfg->statelog_from = t + 1;
        if (statelog_tick(*slog, sim, ck, arena, t,
                          (int64_t)sim->main_rand.draw_count) != 0)
            _exit(TR_TICK_TAPE_FAIL);
    }
    /* The rng trace starts at the resume tick like the state log: the
     * differ compares per-tick draws, which a missing B trace would report
     * as 0 for every tick. */
    if (cfg->rng_trace && !*rng_out) {
        char cmd[TR_TICK_TAPE_PATH + 64];
        snprintf(cmd, sizeof(cmd), "zstd -3 -q -f -o '%s/rng.zst'", cfg->statelog_dir);
        *rng_out = popen(cmd, "w");
        if (!*rng_out)
            _exit(TR_TICK_TAPE_FAIL);
        sim->main_rand.verify = 1;
        sim->main_rand.calls = sim->main_draws;
        sim->main_rand.call_cap = TR_TICK_DRAW_CAP;
    }
    if (cfg->rng_trace_gen && !*rng_gen_out) {
        char cmd[TR_TICK_TAPE_PATH + 64];
        snprintf(cmd, sizeof(cmd), "zstd -3 -q -f -o '%s/rng-gen.zst'", cfg->statelog_dir);
        *rng_gen_out = popen(cmd, "w");
        if (!*rng_gen_out)
            _exit(TR_TICK_TAPE_FAIL);
        sim->gen_rand.verify = 1;
        sim->gen_rand.calls = sim->gen_draws;
        sim->gen_rand.call_cap = TR_TICK_DRAW_CAP;
    }
}

/* tick_tape --resume SOCK --set k=v ...: hand the frozen state its pass-2
 * keys and wait for its exit code. Exit 4 when the snapshot is gone. */
static int resume_main(const char *path, int argc, char **argv)
{
    char req[65536];
    size_t rn = 0;
    struct sockaddr_un sa;
    int sock, i, tries;
    int32_t code = TR_TICK_TAPE_FAIL;
    ssize_t got;
    for (i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--set") == 0 && i + 1 < argc && is_run_key(argv[i + 1])) {
            size_t ln = strlen(argv[i + 1]) + 1;
            if (rn + ln >= sizeof(req))
                break;
            memcpy(req + rn, argv[i + 1], ln);
            rn += ln;
            i++;
        }
    }
    if (rn == 0)
        req[rn++] = 0;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof(sa.sun_path))
        return 4;
    memcpy(sa.sun_path, path, strlen(path) + 1);
    /* The child binds within microseconds of its fork, but a fail at the
     * snapshot's own tick can race the AUX line: retry briefly. */
    for (tries = 0; tries < 500; tries++) {
        sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock >= 0 && connect(sock, (struct sockaddr *)&sa, sizeof(sa)) == 0)
            break;
        if (sock >= 0)
            close(sock);
        sock = -1;
        usleep(10000);
    }
    if (sock < 0) {
        fprintf(stderr, "resume: no snapshot at %s\n", path);
        return 4;
    }
    if (send_fds(sock, req, rn, 1, 2) != 0) {
        close(sock);
        return TR_TICK_TAPE_FAIL;
    }
    got = read(sock, &code, sizeof(code));
    close(sock);
    return got == (ssize_t)sizeof(code) ? code : TR_TICK_TAPE_FAIL;
}

static int tape_main(int argc, char **argv)
{
    tape_cfg cfg;
    tape_meta meta;
    void *mem = NULL;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_tick_sim_t *sim = NULL;
    tr_tick_action_t *actions = NULL;
    char err[512];
    char json_path[TR_TICK_TAPE_PATH];
    int32_t run_ticks;
    int32_t t = 0;
    int rc;
    int client_ident = 0;
    double t0;
    double elapsed;
    uint64_t draws_before;
    uint64_t draws_origin = 0;
    int32_t resume_tick = 0;
    int32_t resume_aim_x = INT32_MIN;
    int32_t probe_npc_slot = -1;
    int32_t probe_npc2_slot = -1;
    /* probe.dresser: the dresser's aim tile, captured from the feet tile at
     * tick 0 (the player may move before the interaction window). */
    int32_t probe_dresser_x = 0;
    int32_t probe_dresser_y = 0;
    /* probe.pound / probe.rig target: the probe.tile anchor, captured at
     * tick 0 (the placement block below owns the coordinates). */
    int32_t probe_ptile_x = -1;
    int32_t probe_ptile_y = -1;
    /* probe.tileuse: the target tile's center pixel and first click tick,
     * resolved from the probe.tiles feet base at tick 0. */
    int32_t probe_tileuse_x = 0;
    int32_t probe_tileuse_y = 0;
    int32_t probe_tileuse_t = -1;
    int32_t probe_golf_x = 0;
    int32_t probe_golf_y = 0;
    int32_t probe_orb_x = 0;
    int32_t probe_orb_y = 0;
    int32_t resume_aim_y = 0;
    tr_tick_statelog_t *slog = NULL;
    FILE *rng_out = NULL;
    FILE *rng_gen_out = NULL;
    int mismatches = 0;
    /* The frozen COW states (snap_every), newest last: handed to pass 2 on
     * a failure, killed when the run passes. */
    pid_t snap_pids[3];
    int32_t snap_ticks[3];
    int snap_n = 0;
    char note[9216];
    int32_t slot;
    double sim_s = 0.0;
    double load_s = 0.0;
    double tick_t0;
    int insn_fd = -1;
    int cyc_fd = -1;
    long long insn = -1;
    long long cyc = -1;

    cfg_init(&cfg);
    rc = parse_args(&cfg, argc, argv, stderr);
    if (rc != TR_TICK_TAPE_OK)
        return rc;
    if (g_prealloc_arena && cfg.workers > 1) {
        fprintf(stderr, "batch needs workers = 1\n");
        return TR_TICK_TAPE_CONFIG;
    }
    OPENSSL_init_crypto(OPENSSL_INIT_ATFORK, NULL);
    tr_tick_set_col_shift_hook(col_hash_drain_hook);
    if (join2(json_path, sizeof(json_path), cfg.tape_dir, "tape.json") != 0) {
        fprintf(stderr, "path too long\n");
        return TR_TICK_TAPE_CONFIG;
    }
    if (parse_tape_json(json_path, &meta, stderr) != 0)
        return TR_TICK_TAPE_FAIL;
    run_ticks = meta.ticks;
    if (cfg.have_ticks && cfg.ticks < run_ticks)
        run_ticks = cfg.ticks;
    if (cfg.probe && cfg.have_ticks && cfg.ticks > meta.ticks) {
        /* Port-only probes may run past the recorded tape (critters lane):
         * the extra ticks get blank records (no digest, no RNG check; probe
         * mode already skips those) and the tape's last action holds. */
        tape_rec *grown = realloc(meta.recs, (size_t)cfg.ticks * sizeof(*grown));
        int32_t i;
        if (!grown) {
            fprintf(stderr, "probe ticks: out of memory\n");
            free(meta.recs);
            return TR_TICK_TAPE_FAIL;
        }
        meta.recs = grown;
        /* A run past the tape is a what-if: the recorded digests (and the aux
         * check gated on them) no longer apply, so drop them all. */
        for (i = 0; i < meta.ticks; i++)
            meta.recs[i].digest[0] = 0;
        for (i = meta.ticks; i < cfg.ticks; i++) {
            memset(&meta.recs[i], 0, sizeof(meta.recs[i]));
            meta.recs[i].tick = i + 1;
        }
        run_ticks = cfg.ticks;
    }
    if (run_ticks < 1) {
        fprintf(stderr, "ticks must be positive\n");
        free(meta.recs);
        return TR_TICK_TAPE_CONFIG;
    }

    actions = (tr_tick_action_t *)calloc((size_t)run_ticks, sizeof(*actions));
    if (!actions) {
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    g_tape_cut = run_ticks < meta.ticks;
    if (load_actions(meta.action_tape, run_ticks, actions, stderr) != 0) {
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }

    mem = g_prealloc_arena ? g_prealloc_arena : malloc(TR_TICK_TAPE_ARENA);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!mem || !sim) {
        fprintf(stderr, "out of memory\n");
        tape_free_mem(mem);
        tape_free_sim(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    tr_ck_arena_init(&arena, mem, TR_TICK_TAPE_ARENA);
    g_tape_arena_ref = &arena;
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    t0 = wall_seconds();
    tprof_begin(TPROF_LOAD);
    rc = tr_tick_checkpoint_load(cfg.resume_dir[0] ? cfg.resume_dir : meta.input, &arena, &ck, err,
                                 sizeof(err));
    tprof_end(TPROF_LOAD);
    if (rc != TR_CK_OK) {
        fprintf(stderr, "load input failed rc=%d %s\n", rc, err);
        tape_free_mem(mem);
        tape_free_sim(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    if (getenv("TICK_TAPE_TIMING"))
        fprintf(stderr, "TIMING checkpoint_load %.3f\n", wall_seconds() - t0);
    rc = tr_tick_sim_load(sim, &ck);
    if (rc == TR_TICK_OK)
        tr_tick_sim_repair_projectile_damage_types(sim);
    if (getenv("TICK_TAPE_TIMING"))
        fprintf(stderr, "TIMING sim_load %.3f\n", wall_seconds() - t0);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim load failed rc=%d %s\n", rc, sim->err);
        tr_tick_checkpoint_release(&ck);
        tape_free_mem(mem);
        tape_free_sim(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    memset(&sim->bestiary, 0, sizeof(sim->bestiary));
    {
        double ta = wall_seconds();
        aux_load(cfg.tape_dir, sim);
        if (getenv("TICK_TAPE_TIMING"))
            fprintf(stderr, "TIMING aux_load %.3f\n", wall_seconds() - ta);
    }
    g_in_ident = ck.identity;
    /* CaptureCurrent rebuilds identity.json (oracle binary / tick source).
     * Use the tape's captured identity so the root matches that capture. */
    {
        char idpath[TR_TICK_TAPE_PATH];
        char *idbytes = NULL;
        size_t idn = 0;
        if (join2(idpath, sizeof(idpath), cfg.tape_dir,
                  "final/sections/identity.json") == 0
            && read_all(idpath, &idbytes, &idn) == 0 && idbytes && idn > 0) {
            ck.identity.bytes = (const uint8_t *)idbytes;
            ck.identity.size = idn;
            client_ident = identity_is_client(idbytes, idn);
            tr_ck_sha256(ck.identity.bytes, ck.identity.size, ck.identity.digest);
            tr_ck_hex32(ck.identity.digest, ck.identity.digest_hex);
            memcpy(ck.section_digest[0], ck.identity.digest, TR_CK_DIGEST_LEN);
            tr_ck_hex32(ck.section_digest[0], ck.section_hex[0]);
        }
    }
    {
        double tb = wall_seconds();
        tr_ambient_wind_start(sim);
        if (getenv("TICK_TAPE_TIMING"))
            fprintf(stderr, "TIMING wind %.3f\n", wall_seconds() - tb);
        tb = wall_seconds(); /* marker: after wind */ (void)tb;
    }
    sim->scene_scan_cache = cfg.scene_cache_off ? 0 : 1;
    sim->waterfall_lights = cfg.waterfall_lights;
    sim->client_skies = cfg.client_skies;
    /* Oracle 0125 tapes say so in tape.json; the key overrides. */
    if (!cfg.draw_writes_set && meta.draw_writes) {
        cfg.draw_writes = meta.draw_writes;
        cfg.draw_dust_kill = 1;
    }
    sim->draw_dust_kill = cfg.draw_dust_kill;
    sim->draw_writes_0125 = cfg.draw_writes;
    sim->server_particles = meta.server_particles;
    /* Tape runs many ticks; skip per-draw transcripts. draw_count still
     * advances. */
    sim->main_rand.verify = 0;
    sim->gen_rand.verify = 0;
    sim->main_rand.calls = NULL;
    sim->gen_rand.calls = NULL;

    /* LuminiteTickTape.PinTickIdentity LuminiteTickTape.cs:141. */
    sim->world.ded_serv = 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    sim->world.wave_quality = 0;
    sim->world.use_heat_distortion = 0;
    sim->world.use_storm_effects = 0;
    /* Aimed tapes (non-zero mouse) match PinTickIdentity setting
     * releaseUseItem true. Idle e0 tapes keep the restored 0. */
    {
        int32_t ai;
        int aimed = 0;
        for (ai = 0; ai < run_ticks; ai++) {
            if (actions[ai].mouse_x != 0 || actions[ai].mouse_y != 0 || actions[ai].aim_npc1) {
                aimed = 1;
                break;
            }
        }
        /* LuminiteTickTape.cs:96 FilmQuickKeys (both modes). */
        {
            int32_t qi;
            for (qi = 0; qi < run_ticks; qi++) {
                if (actions[qi].quickheal || actions[qi].quickmana || actions[qi].quickbuff
                    || actions[qi].mount || actions[qi].throw_key)
                    sim->film_quick_keys = 1;
            }
        }
        /* Oracle 0123: abort tapes take NewGore/CombatText's server return. */
        sim->server_cosmetics = cfg.server_cosmetics_set ? cfg.server_cosmetics : !cfg.full_update;
        if (cfg.full_update) {
            /* LuminiteTickTape.PinTickIdentity with player_update = full:
             * releaseUseItem true, the interact list kept, no abort. */
            int32_t pi;
            int32_t fi;
            sim->player_update_full = 1;
            for (pi = 0; pi < sim->player_count && pi < TR_TICK_SIM_PLAYER_CAP; pi++)
                sim->players[pi].release_use_item = 1;
            /* The oracle's full mode turns off Main.ignoreErrors (an
             * exception stops the tape) and Main.showItemText (pickup
             * popup text needs fonts). */
            sim->world.ignore_errors = 0;
            sim->world.show_item_text = 0;
            for (pi = 0; pi < ck.players.count; pi++) {
                tr_ck_value_t *obj;
                int pr = tr_tick_player_pool_patch_bool(&ck, pi, "releaseUseItem", 1,
                                                        NULL, NULL);
                if (pr < 0) {
                    fprintf(stderr, "lazy player slot %d patch failed\n", (int)pi);
                    exit(1);
                }
                if (pr > 0)
                    continue; /* raw bytes patched; the tree never existed */
                if (ck.players.shared && ck.players.shared[pi]) {
                    /* Shared-tree slot: the aliased prototype's tree is
                     * this slot's tree but for whoAmI, and the pin edit is
                     * identical for every twin, so edit the prototype once
                     * through the alias. No per-slot clone: the splice
                     * materializes group leaders and the twin memo
                     * rebuilds the retained bytes. */
                    obj = &ck.players.objects[pi];
                    if (!obj || obj->kind != TR_CK_KIND_OBJECT)
                        continue;
                    for (fi = 0; fi < obj->n; fi++) {
                        if (obj->u.object.names[fi]
                            && strcmp(obj->u.object.names[fi], "releaseUseItem") == 0
                            && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL
                            && !obj->u.object.fields[fi].b) {
                            obj->u.object.fields[fi].b = 1;
                            ck.player_tree_edited[pi] = 1;
                        }
                    }
                    continue;
                }
                if (tr_tick_player_pool_decode(&ck, pi) != TR_CK_OK) {
                    fprintf(stderr, "lazy player slot %d decode failed\n", (int)pi);
                    exit(1);
                }
                if (tr_tick_player_pool_materialize(&ck, pi) != TR_CK_OK) {
                    fprintf(stderr, "lazy player slot %d materialize failed\n", (int)pi);
                    exit(1);
                }
                obj = &ck.players.objects[pi];
                if (!obj || obj->kind != TR_CK_KIND_OBJECT)
                    continue;
                for (fi = 0; fi < obj->n; fi++) {
                    if (obj->u.object.names[fi]
                        && strcmp(obj->u.object.names[fi], "releaseUseItem") == 0
                        && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL
                        && !obj->u.object.fields[fi].b) {
                        obj->u.object.fields[fi].b = 1;
                        ck.player_tree_edited[pi] = 1;
                    }
                }
            }
        } else if (aimed || cfg.abort_pins_all) {
            int32_t pi;
            int32_t fi;
            sim->player_update_abort = 1;
            /* LuminiteTickTape.PinTickIdentity LuminiteTickTape.cs:269.
             * releaseUseItem true on every slot. */
            for (pi = 0; pi < sim->player_count && pi < TR_TICK_SIM_PLAYER_CAP;
                 pi++)
                sim->players[pi].release_use_item = 1;
            /* LuminiteTickTape.PinTickIdentity LuminiteTickTape.cs:259.
             * Null the interact list so Player.Update still aborts at
             * 21230. Idle e0 gold keeps the restored List. Also set
             * releaseUseItem on every serialized slot. */
            for (pi = 0; pi < ck.players.count; pi++) {
                tr_ck_value_t *obj;
                int probe_null = 0;
                int pr = tr_tick_player_pool_patch_bool(&ck, pi, "releaseUseItem", 1,
                                                        "_projectilesToInteractWith",
                                                        &probe_null);
                if (pr < 0) {
                    fprintf(stderr, "lazy player slot %d patch failed\n", (int)pi);
                    exit(1);
                }
                if (pr > 0 && probe_null)
                    continue; /* raw patch is the whole edit for this slot */
                if (pr > 0)
                    pr = 0; /* the list needs nulling: take the tree path */
                if (ck.players.shared && ck.players.shared[pi]) {
                    /* Shared-tree slot: the aliased prototype's tree is
                     * this slot's tree but for whoAmI, and the pin edit is
                     * identical for every twin, so edit the prototype once
                     * through the alias. No per-slot clone: the splice
                     * materializes group leaders and the twin memo
                     * rebuilds the retained bytes. */
                    obj = &ck.players.objects[pi];
                    if (!obj || obj->kind != TR_CK_KIND_OBJECT)
                        continue;
                    for (fi = 0; fi < obj->n; fi++) {
                        if (!obj->u.object.names[fi])
                            continue;
                        if (strcmp(obj->u.object.names[fi],
                                   "_projectilesToInteractWith") == 0
                            && obj->u.object.fields[fi].kind != TR_CK_KIND_NULL) {
                            obj->u.object.fields[fi].kind = TR_CK_KIND_NULL;
                            ck.player_tree_edited[pi] = 1;
                        }
                        if (strcmp(obj->u.object.names[fi], "releaseUseItem") == 0
                            && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL
                            && !obj->u.object.fields[fi].b) {
                            obj->u.object.fields[fi].b = 1;
                            ck.player_tree_edited[pi] = 1;
                        }
                    }
                    continue;
                }
                if (pr == 0 && tr_tick_player_pool_decode(&ck, pi) != TR_CK_OK) {
                    fprintf(stderr, "lazy player slot %d decode failed\n", (int)pi);
                    exit(1);
                }
                if (pr == 0 && tr_tick_player_pool_materialize(&ck, pi) != TR_CK_OK) {
                    fprintf(stderr, "lazy player slot %d materialize failed\n", (int)pi);
                    exit(1);
                }
                obj = &ck.players.objects[pi];
                if (!obj || obj->kind != TR_CK_KIND_OBJECT)
                    continue;
                for (fi = 0; fi < obj->n; fi++) {
                    if (!obj->u.object.names[fi])
                        continue;
                    if (strcmp(obj->u.object.names[fi],
                               "_projectilesToInteractWith") == 0
                        && obj->u.object.fields[fi].kind != TR_CK_KIND_NULL) {
                        obj->u.object.fields[fi].kind = TR_CK_KIND_NULL;
                        ck.player_tree_edited[pi] = 1;
                    }
                    if (strcmp(obj->u.object.names[fi], "releaseUseItem") == 0
                        && obj->u.object.fields[fi].kind == TR_CK_KIND_BOOL
                        && !obj->u.object.fields[fi].b) {
                        obj->u.object.fields[fi].b = 1;
                        ck.player_tree_edited[pi] = 1;
                    }
                }
            }
        }
    }
    if (getenv("TICK_TAPE_TIMING"))
        fprintf(stderr, "TIMING pin_patch %.3f\n", wall_seconds() - t0);

    /* Oracle strip 0083: full tapes are recorded as a single-player client,
     * and the captured identity says dedicated_server false. Run the client
     * frame (src/tick/client_frame.c) around every world update. */
    /* Oracle 0099 (LuminiteTickTape.ArenaStart; tick_env te_setup and
     * --battle): tile updates at rate 0, critters despawned after
     * NPC.SpawnNPC, cuttable tiles cleared, a Battle buff on every slot. */
    if (meta.arena_tile_updates_off)
        sim->tile_updates_frozen = 1;
    if (meta.arena_spawns_off)
        sim->arena_no_spawns = 1;
    if (meta.arena_liquid_off)
        sim->arena_liquid_off = 1;
    sim->film_double_tap = meta.film_double_tap ? 1 : 0;
    if (meta.arena) {
        tr_world_t *aw = &ck.world;
        int32_t ax;
        int32_t ay;
        sim->arena_despawn_critters = 1;
        for (ax = 0; ax < aw->width; ax++) {
            for (ay = 0; ay < aw->height; ay++) {
                size_t id = tr_tile_id(aw, ax, ay);
                uint16_t tt = aw->tile_type[id];
                if ((aw->state[id].bits & TR_STATE_ACTIVE) && tt < 699 && sim->world.tile_cut[tt]) {
                    aw->state[id].bits &= ~TR_STATE_ACTIVE;
                    aw->tile_type[id] = 0;
                    aw->state[id].frame_x = 0;
                    aw->state[id].frame_y = 0;
                    tr_tick_mark_tile_dirty(&ck, ax, ay);
                }
            }
        }
    }
    if (meta.arena_battle) {
        int32_t bp;
        for (bp = 0; bp < sim->player_count && bp < TR_TICK_SIM_PLAYER_CAP; bp++) {
            tr_tick_player_t *bpl = &sim->players[bp];
            int32_t b;
            for (b = 0; b < (int32_t)(sizeof(bpl->buff_type) / sizeof(bpl->buff_type[0])); b++) {
                if (bpl->buff_type[b] <= 0 || bpl->buff_time[b] <= 0) {
                    bpl->buff_type[b] = 13;
                    bpl->buff_time[b] = 25200;
                    break;
                }
            }
        }
    }
    /* Oracle 0103: Main.rand reseeded after the restore and the arena setup. */
    if (meta.has_seed)
        tr_rng_stream_seed(&sim->main_rand, meta.main_rand_seed);
    if (cfg.full_update && client_ident) {
        rc = tr_client_frame_start(sim);
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "FAIL client frame start %s\n", sim->err);
            goto fail;
        }
    }
    if (cfg.resume_dir[0]) {
        if (snap_overlay(sim, cfg.resume_dir, &resume_tick, &resume_aim_x, &resume_aim_y) != 0)
            goto fail;
        if (resume_tick < 0 || resume_tick >= run_ticks) {
            fprintf(stderr, "resume: snapshot tick %d outside the run (%d ticks)\n",
                    (int)resume_tick, (int)run_ticks);
            goto fail;
        }
        fprintf(stderr, "resume: from tick %d (%s)\n", (int)resume_tick, cfg.resume_dir);
    }

    load_s = wall_seconds() - t0;
    if (getenv("TICK_TAPE_TIMING"))
        fprintf(stderr, "TIMING setup_done %.3f\n", load_s);
    if (g_serve_path) {
        /* Fork server: the parent never returns; a request's child goes on
         * with its run keys. Tick count and cut follow the request. */
        static char base_dir[TR_TICK_TAPE_PATH];
        snprintf(base_dir, sizeof(base_dir), "%s.base", g_serve_path);
        gb_sim = sim;
        gb_ck = &ck;
        gb_arena = &arena;
        gb_slog = &slog;
        gb_tick = resume_tick;
        gb_draws_origin = &draws_origin;
        gb_dir = base_dir;
        g_base_capture = base_capture;
        if (!getenv("TICK_SERVE_NO_PREPACK")) {
            /* Store the restored state and build the retained collections
             * pack once here, so a request's digest ticks splice only the
             * slots changed since the restore (the first digest's pack
             * build is about 1 s of a short replay). */
            err[0] = 0;
            if (tr_tick_sim_store(sim, &ck) != TR_TICK_OK
                || tr_tick_checkpoint_prepare_statelog(&ck, &arena, err, sizeof(err)) != TR_CK_OK)
                fprintf(stderr, "serve: prepack skipped: %s\n", err);
        }
        if (serve_loop(&cfg) != 0)
            goto fail;
        if (slog && !cfg.statelog_base) {
            slog = NULL; /* a full log of its own (below) */
            sim->par_for = NULL;
            sim->par_ud = NULL;
        }
        if (slog) {
            if (cfg.statelog_dir[0] && cfg.statelog_state) {
                FILE *bf;
                char bp[TR_TICK_TAPE_PATH + 16];
                err[0] = 0;
                /* base.txt first: a reader that sees state.zst sees it. */
                if (mkdir(cfg.statelog_dir, 0755) != 0 && errno != EEXIST) {
                    fprintf(stderr, "FAIL statelog dir %s\n", cfg.statelog_dir);
                    goto fail;
                }
                snprintf(bp, sizeof(bp), "%s/base.txt", cfg.statelog_dir);
                bf = fopen(bp, "w");
                if (!bf) {
                    fprintf(stderr, "FAIL statelog base.txt\n");
                    goto fail;
                }
                fprintf(bf, "%s\n", base_dir);
                fclose(bf);
                if (tr_tick_statelog_attach(slog, cfg.statelog_dir, &ck, err, sizeof(err)) != 0) {
                    fprintf(stderr, "FAIL statelog attach %s\n", err);
                    goto fail;
                }
            } else {
                slog = NULL;
                sim->par_for = NULL;
                sim->par_ud = NULL;
            }
        }
        g_serve_path = NULL;
        load_s = 0.0;
        t0 = wall_seconds(); /* wall_s from the fork, not the server's load */
        if (cfg.have_ticks && cfg.ticks < run_ticks)
            run_ticks = cfg.ticks;
        g_tape_cut = run_ticks < meta.ticks;
    }
    if (cfg.render_dir[0]) {
        int32_t px;
        int32_t py;
        uint8_t *img;
        player_tile(sim, &px, &py);
        img = render_window(&ck.world, px - RENDER_W / 2, py - RENDER_H / 2,
                            sim->world.world_surface);
        if (!img || (mkdir(cfg.render_dir, 0755) != 0 && errno != EEXIST)
            || write_ppm(cfg.render_dir, "tick0-native.ppm", img,
                         RENDER_W / 2, RENDER_H / 2) != 0)
            fprintf(stderr, "render tick0 failed\n");
        free(img);
    }
    if (cfg.statelog_dir[0]) {
        if (cfg.workers > 1) {
            fprintf(stderr, "statelog needs workers = 1\n");
            goto fail;
        }
        err[0] = 0;
        /* A window that starts past the last tick logs the last tick. */
        if (cfg.statelog_from > run_ticks)
            cfg.statelog_from = run_ticks;
        if (!cfg.statelog_state) {
            if (mkdir(cfg.statelog_dir, 0755) != 0 && errno != EEXIST) {
                fprintf(stderr, "FAIL statelog dir %s\n", cfg.statelog_dir);
                goto fail;
            }
        } else if (!slog) {
        slog = tr_tick_statelog_open(cfg.statelog_dir, &ck, err, sizeof(err));
        if (!slog) {
            fprintf(stderr, "FAIL statelog open %s\n", err);
            goto fail;
        }
        tr_tick_statelog_set_threads(slog, statelog_threads_auto(cfg.statelog_threads));
        sim->par_for = tr_tick_statelog_par_for;
        sim->par_ud = slog;
        snprintf(note, sizeof(note), "input=%s tape=%s ticks=%d player_update=%s",
                 meta.input, meta.action_tape, (int)run_ticks,
                 cfg.full_update ? "full" : "abort");
        tr_tick_statelog_text(slog, resume_tick, "tape", note);
        draws_origin = cfg.resume_dir[0] ? 0 : sim->main_rand.draw_count;
        if (cfg.statelog_from <= resume_tick
            && statelog_tick(slog, sim, &ck, &arena, resume_tick,
                             cfg.resume_dir[0] ? (int64_t)(sim->main_rand.draw_count - draws_origin) : 0) != 0)
            goto fail;
        }
        if (cfg.rng_trace) {
            char cmd[TR_TICK_TAPE_PATH + 64];
            snprintf(cmd, sizeof(cmd), "zstd -3 -q -f -o '%s/rng.zst'", cfg.statelog_dir);
            rng_out = popen(cmd, "w");
            if (!rng_out) {
                fprintf(stderr, "FAIL rng_trace: could not start zstd\n");
                goto fail;
            }
            sim->main_rand.verify = 1;
            sim->main_rand.calls = sim->main_draws;
            sim->main_rand.call_cap = TR_TICK_DRAW_CAP;
        }
        if (cfg.rng_trace_gen) {
            char cmd[TR_TICK_TAPE_PATH + 64];
            snprintf(cmd, sizeof(cmd), "zstd -3 -q -f -o '%s/rng-gen.zst'", cfg.statelog_dir);
            rng_gen_out = popen(cmd, "w");
            if (!rng_gen_out) {
                fprintf(stderr, "FAIL rng_trace_gen: could not start zstd\n");
                goto fail;
            }
            sim->gen_rand.verify = 1;
            sim->gen_rand.calls = sim->gen_draws;
            sim->gen_rand.call_cap = TR_TICK_DRAW_CAP;
        }
        if (cfg.light_log && tr_light_log_open(sim, cfg.statelog_dir, cfg.light_log > 2 ? 2 : cfg.light_log) != 0) {
            fprintf(stderr, "FAIL light_log: could not start zstd\n");
            goto fail;
        }
    } else if (cfg.rng_trace || cfg.rng_trace_gen || cfg.light_log) {
        fprintf(stderr, "rng_trace, rng_trace_gen and light_log need statelog\n");
        goto fail;
    }
    if (cfg.draw_trace && !sim->main_rand.calls) {
        sim->main_rand.verify = 1;
        sim->main_rand.calls = sim->main_draws;
        sim->main_rand.call_cap = TR_TICK_DRAW_CAP;
        sim->gen_rand.verify = 1;
        sim->gen_rand.calls = sim->gen_draws;
        sim->gen_rand.call_cap = TR_TICK_DRAW_CAP;
    }
    if (cfg.bench && cfg.workers > 1) {
        /* Workers block on a start pipe until all are forked, so their
         * tick loops run together. Throughput is every worker's ticks
         * over the window from the first loop start to the last tick's
         * end; the final digests after that are not in the window. */
        int pfd[2];
        int gfd[2];
        int k;
        int ok = 0;
        int started = 0;
        double sum = 0.0;
        double first_t0 = 0.0;
        double last_t1 = 0.0;
        double win;
        fflush(stdout);
        fflush(stderr);
        if (pipe(pfd) != 0 || pipe(gfd) != 0) {
            fprintf(stderr, "FAIL workers pipe\n");
            goto fail;
        }
        for (k = 0; k < cfg.workers; k++) {
            pid_t pid = fork();
            if (pid < 0)
                break;
            if (pid == 0) {
                char go;
                close(pfd[0]);
                close(gfd[1]);
                g_worker_fd = pfd[1];
                if (read(gfd[0], &go, 1) != 1)
                    _exit(TR_TICK_TAPE_FAIL);
                close(gfd[0]);
                goto worker;
            }
            started++;
        }
        close(pfd[1]);
        close(gfd[0]);
        for (k = 0; k < started; k++) {
            ssize_t n = write(gfd[1], "g", 1);
            (void)n;
        }
        close(gfd[1]);
        for (;;) {
            double rec[3];
            ssize_t n = read(pfd[0], rec, sizeof(rec));
            if (n != (ssize_t)sizeof(rec))
                break;
            if (rec[0] > 0.0) {
                ok++;
                sum += rec[0];
                if (first_t0 == 0.0 || rec[1] < first_t0)
                    first_t0 = rec[1];
                if (rec[2] > last_t1)
                    last_t1 = rec[2];
            }
        }
        close(pfd[0]);
        for (k = 0; k < started; k++)
            (void)wait(NULL);
        win = last_t1 - first_t0;
        printf("MULTI tape=%s workers=%d passed=%d ticks_each=%d "
               "window_s=%.4f ticks_per_second=%.1f "
               "sum_worker_ticks_per_second=%.1f\n",
               cfg.tape_dir, cfg.workers, ok, (int)run_ticks, win,
               win > 0.0 ? (double)ok * (double)run_ticks / win : 0.0, sum);
        tr_tick_checkpoint_release(&ck);
        tape_free_mem(mem);
        tape_free_sim(sim);
        free(actions);
        free(meta.recs);
        return ok == cfg.workers ? TR_TICK_TAPE_OK : TR_TICK_TAPE_FAIL;
    }
worker:
    g_loop_t0 = wall_seconds();
    perf_ctl("enable\n");
    if (cfg.bench == 2) {
        insn_fd = insn_counter_open(PERF_COUNT_HW_INSTRUCTIONS);
        cyc_fd = insn_counter_open(PERF_COUNT_HW_CPU_CYCLES);
        if (insn_fd >= 0) {
            ioctl(insn_fd, PERF_EVENT_IOC_RESET, 0);
            ioctl(insn_fd, PERF_EVENT_IOC_ENABLE, 0);
        }
        if (cyc_fd >= 0) {
            ioctl(cyc_fd, PERF_EVENT_IOC_RESET, 0);
            ioctl(cyc_fd, PERF_EVENT_IOC_ENABLE, 0);
        }
    }
    if (cfg.probe) {
        tr_tick_player_t *pp = &sim->players[sim->world.my_player];
        float cx = pp->position.x + (float)(pp->width / 2), cy = pp->position.y + (float)(pp->height / 2);
        int32_t pslot = -1;
        int prc = TR_TICK_OK;
        if (cfg.probe_pets_bought)
            sim->world.npc_bought_cat = sim->world.npc_bought_dog = sim->world.npc_bought_bunny = 1;
        if (cfg.probe_seed & 1)
            sim->world.tenth_anniversary_world = 1;
        if (cfg.probe_seed & 2)
            sim->world.get_good_world = 1;
        if (cfg.probe_seed & 4)
            sim->world.zenith_world = 1;
        if (cfg.probe_seed & 8)
            sim->world.drunk_world = 1;
        if (cfg.probe_seed & 16)
            sim->world.remix_world = 1;
        if (cfg.probe_hardcore)
            pp->difficulty = 2;
        if (cfg.probe_halloween)
            sim->world.halloween = 1;
        if (cfg.probe_xmas)
            sim->world.x_mas = 1;
        if (cfg.probe_eclipse)
            sim->world.eclipse = 1;
        if (cfg.probe_difficulty >= 0.0f) {
            /* DifficultySliderPower slider (CreativePowers.cs 892-915). */
            sim->difficulty_slider.value = cfg.probe_difficulty;
            sim->difficulty_slider.unlocked =
                (uint8_t)(cfg.probe_difficulty_unlocked != 0);
        }
        if (cfg.probe_game_mode >= 0)
            sim->game_mode_override = cfg.probe_game_mode;
        if (cfg.probe_hardmode > 0) {
            /* Port-only world hard mode; downed flags stay 0 (value 2 puts
             * mech1 down) so the global MechBossSpawnersDropRule CanDrop
             * arm runs on valued NPC deaths. */
            sim->world.hard_mode = 1;
            if (cfg.probe_hardmode >= 2)
                sim->world.npc_downed_mech_boss1 = 1;
        }
        if (cfg.probe_moon > 0) {
            /* Port-only night (2) / blood moon night (1): world state no
             * recording reaches from these checkpoints (Main.bloodMoon,
             * Main.cs 922; rolled at night start, Main.cs 56677-56686). */
            sim->world.day_time = 0;
            if (cfg.probe_moon == 1)
                sim->world.blood_moon = 1;
        }
        if (prc == TR_TICK_OK && cfg.probe_chest_name) {
            /* Port-only named chest entries: every Main.chest[n].name =
             * "Probe" so the tick reaches the named cursor-text arms
             * (Player.cs:28631 chest / 25939 dresser). */
            tr_ck_section_t *sec = &sim->ck->bin_section[3];
            int32_t fi;
            for (fi = 0; fi < sec->field_count; fi++) {
                if (sec->fields[fi].name
                    && strcmp(sec->fields[fi].name, "Main.chest") == 0)
                    break;
            }
            if (fi < sec->field_count
                && sec->fields[fi].value.kind == TR_CK_KIND_ARRAY) {
                tr_ck_value_t *arr = &sec->fields[fi].value;
                int32_t ci;
                for (ci = 0; ci < arr->n; ci++) {
                    tr_ck_value_t *obj = &arr->u.seq.items[ci];
                    tr_ck_value_t *name;
                    while (obj && obj->kind == TR_CK_KIND_NULLABLE)
                        obj = obj->u.inner;
                    if (!obj || obj->kind != TR_CK_KIND_OBJECT)
                        continue;
                    name = NULL;
                    for (int32_t fj = 0; fj < obj->n; fj++) {
                        if (obj->u.object.names[fj]
                            && strcmp(obj->u.object.names[fj], "name") == 0) {
                            name = &obj->u.object.fields[fj];
                            break;
                        }
                    }
                    if (!name)
                        continue;
                    name->kind = TR_CK_KIND_STRING;
                    name->u.str.ptr = "Probe";
                    name->u.str.len = 5;
                }
                tr_tick_collections_touch(sim->ck, "Main.chest");
            }
        }
        if (cfg.probe_night && cfg.probe_npc >= 0) {
            /* Standalone night for NPC probes (Main.dayTime = false; the
             * 13724 boot time is a valid night value, < 28800). */
            sim->world.day_time = 0;
        }
        if (cfg.probe_npc >= 0) {
            float ai3 = (cfg.probe_mech_queen && cfg.probe_npc == 127) ? 1.0f
                        : (float)cfg.probe_npc_ai3;
            prc = tr_npc_new(sim, (int32_t)cx + 160, (int32_t)cy, cfg.probe_npc, 0, 0.f, 0.f, 0.f, ai3, 255, &pslot);
            probe_npc_slot = pslot;
        }
        if (prc == TR_TICK_OK && cfg.probe_npc2 >= 0) {
            int32_t pslot2 = -1;
            /* probe.mech_queen lifts the companion NPC above rockLayer so
             * the Destroyer's below-rockLayer sweep (NPC.cs 37497-37503)
             * does not deactivate it on tick 1 (port-only). */
            int32_t y2 = cfg.probe_mech_queen ? (int32_t)cy - 1200 : (int32_t)cy;
            prc = tr_npc_new(sim, (int32_t)cx - 160, y2, cfg.probe_npc2, 0, 0.f, 0.f, 0.f, 0.f, 255, &pslot2);
            probe_npc2_slot = pslot2;
        }
        if (prc == TR_TICK_OK && cfg.probe_mech_queen) {
            /* Port-only zenith spawn: one orbiting Probe (139, ai[2] = the
             * probe.npc2 slot, ai[3] = 1), like NPC.cs 65186-65187 where
             * ai[2] = the Destroyer slot. mode 2 instead spawns the Probe
             * on its target's position (leash arm needs distance < 120). */
            int32_t pslot3 = -1;
            if (cfg.probe_mech_queen >= 2) {
                const tr_tick_player_t *tp = &sim->players[0];
                prc = tr_npc_new(sim, (int32_t)tp->position.x, (int32_t)tp->position.y,
                                 139, 0, 0.f, 0.f, 0.f, 0.f, 255, &pslot3);
            } else {
                prc = tr_npc_new(sim, (int32_t)cx, (int32_t)cy, 139, 0, 0.f, 0.f,
                                 (float)(probe_npc2_slot >= 0 ? probe_npc2_slot : 0),
                                 1.0f, 255, &pslot3);
            }
            (void)pslot3;
        }
        if (prc == TR_TICK_OK && cfg.probe_drop_item > 0) {
            float dx = cx, dy = cy;
            int32_t islot = -1;
            if (probe_npc_slot >= 0 && probe_npc_slot < sim->npc_count) {
                dx = sim->npcs[probe_npc_slot].position.x;
                dy = sim->npcs[probe_npc_slot].position.y;
            }
            prc = tr_item_new_item(sim, (int32_t)dx, (int32_t)dy, 16, 16, cfg.probe_drop_item, 1, -1,
                                   &islot);
        }
        if (prc == TR_TICK_OK && cfg.probe_convert >= 0)
            prc = tr_tick_worldgen_convert(sim, (int32_t)(cx / 16.0f), (int32_t)(cy / 16.0f) + 2,
                                           cfg.probe_convert, 4);
        if (prc == TR_TICK_OK && cfg.probe_gas_trap > 0) {
            int32_t gx = 0, gy = 0, gc = 0;
            while (gc < 8000 && !tr_player_chest_xy(sim, gc, &gx, &gy))
                gc++;
            prc = tr_player_chest_set_item(sim, gc, 0, 5346, cfg.probe_gas_trap);
            if (prc == TR_TICK_OK) {
                fprintf(stderr, "probe gas_trap chest %d at %d,%d\n", (int)gc, (int)gx, (int)gy);
                prc = tr_player_gas_trap_check(sim, gx, gy);
            }
        }
        if (prc == TR_TICK_OK && cfg.probe_big_mimic > 0) {
            int32_t gx = 0, gy = 0, gc = 0, gs, summon = 0;
            const tr_world_t *gw = &sim->ck->world;
            /* The first chest on a BasicChest tile other than the locked
             * gold / shadow chest styles 5-6 the check skips. */
            for (; gc < 8000; gc++) {
                int32_t tt, st;
                if (!tr_player_chest_xy(sim, gc, &gx, &gy) || gx < 0 || gy < 0
                    || gx >= gw->width || gy >= gw->height)
                    continue;
                tt = (int32_t)gw->tile_type[tr_tile_id(gw, gx, gy)];
                st = (int32_t)gw->state[tr_tile_id(gw, gx, gy)].frame_x / 36;
                if (tr_tile_sets_basic_chest(tt) && (tt != 21 || st < 5 || st > 6))
                    break;
            }
            sim->world.hard_mode = 1;
            for (gs = 0; prc == TR_TICK_OK && gs < 40; gs++)
                prc = tr_player_chest_set_item(sim, gc, gs, gs == 0 ? cfg.probe_big_mimic : 0,
                                               gs == 0 ? 1 : 0);
            if (prc == TR_TICK_OK) {
                prc = tr_player_big_mimic_check(sim, gx, gy, &summon);
                fprintf(stderr, "probe big_mimic chest %d at %d,%d summon %d\n", (int)gc, (int)gx,
                        (int)gy, summon);
            }
        }
        if (prc == TR_TICK_OK && cfg.probe_shake > 0) {
            int32_t sx = -1, sy = -1, si;
            if (cfg.probe_night)
                sim->world.day_time = 0;
            prc = tr_tick_shake_tree_probe(sim, cfg.probe_shake_ground, cfg.probe_shake, &sx, &sy);
            fprintf(stderr, "probe shake tree %d,%d rc=%d npcs:", (int)sx, (int)sy, prc);
            for (si = 0; si < sim->npc_count && si < 200; si++)
                if (sim->npcs[si].active)
                    fprintf(stderr, " %d", (int)sim->npcs[si].type);
            fprintf(stderr, " items:");
            for (si = 0; si < sim->item_count && si < 400; si++)
                if (sim->items[si].active)
                    fprintf(stderr, " %d", (int)sim->items[si].type);
            fprintf(stderr, " projs:");
            for (si = 0; si < sim->projectile_count && si < 1000; si++)
                if (sim->projectiles[si].active)
                    fprintf(stderr, " %d", (int)sim->projectiles[si].type);
            fprintf(stderr, "\n");
        }
        if (prc == TR_TICK_OK && cfg.probe_item >= 0) {
            prc = tr_item_set_defaults(sim,&pp->inventory[0], cfg.probe_item);
            pp->selected_item = 0;
        }
        if (prc == TR_TICK_OK && cfg.probe_mouse >= 0) {
            prc = tr_item_set_defaults(sim,&sim->world.mouse_item, cfg.probe_mouse);
            if (prc == TR_TICK_OK)
                sim->world.mouse_item.stack = 1;
        }
        if (prc == TR_TICK_OK && cfg.probe_fav >= 0) {
            if (cfg.probe_fav > 58) {
                fprintf(stderr, "FAIL tick=0 probe.fav slot %d\n", (int)cfg.probe_fav);
                goto fail;
            }
            /* Slot 58 favors Main.mouseItem (the throw clause skips a
             * favorited selected item, so the favorited DropSelectedItem arm
             * only runs on the mouse slot, Player.cs:3591+3609). */
            if (cfg.probe_fav == 58)
                sim->world.mouse_item.favorited = 1;
            else
                pp->inventory[cfg.probe_fav].favorited = 1;
        }
        if (prc == TR_TICK_OK && cfg.probe_invui)
            sim->world.player_inventory = 1;
        if (prc == TR_TICK_OK && cfg.probe_proj >= 0)
            prc = tr_projectile_new(sim, cx, cy, 1.f, 0.f, cfg.probe_proj, 10, 1.f, sim->world.my_player, 0.f, 0.f, 0.f, &pslot);
        if (prc == TR_TICK_OK && cfg.probe_buff >= 0)
            prc = tr_player_add_buff(sim, pp, cfg.probe_buff, 300, 1);
        if (prc == TR_TICK_OK && cfg.probe_inv[0]) {
            const char *q = cfg.probe_inv;
            while (prc == TR_TICK_OK && *q) {
                int pt = 0, st = 0, sl = 0, used = 0;
                if (sscanf(q, "%d:%d@%d%n", &pt, &st, &sl, &used) != 3 || sl < 0 || sl >= 59) {
                    fprintf(stderr, "FAIL tick=0 probe.inv entry %s\n", q);
                    goto fail;
                }
                prc = tr_item_set_defaults(sim,&pp->inventory[sl], pt);
                if (prc == TR_TICK_OK && pt > 0)
                    pp->inventory[sl].stack = st;
                q += used;
                if (*q == ';')
                    q++;
            }
        }
        if (prc == TR_TICK_OK && cfg.probe_bank4[0]) {
            const char *q = cfg.probe_bank4;
            while (prc == TR_TICK_OK && *q) {
                int pt = 0, st = 0, sl = 0, used = 0;
                if (sscanf(q, "%d:%d@%d%n", &pt, &st, &sl, &used) != 3
                    || sl < 0 || sl >= 40) {
                    fprintf(stderr, "FAIL tick=0 probe.bank4 entry %s\n", q);
                    goto fail;
                }
                prc = tr_item_set_defaults(sim,&pp->bank4_item[sl], pt);
                if (prc == TR_TICK_OK && pt > 0)
                    pp->bank4_item[sl].stack = st;
                q += used;
                if (*q == ';')
                    q++;
            }
        }
        if (prc == TR_TICK_OK && cfg.probe_armor[0]) {
            const char *q = cfg.probe_armor;
            while (prc == TR_TICK_OK && *q) {
                int sl = 0, pt = 0, used = 0;
                tr_tick_item_t ai;
                if (sscanf(q, "%d,%d%n", &sl, &pt, &used) != 2 || sl < 0 || sl >= 20) {
                    fprintf(stderr, "FAIL tick=0 probe.armor entry %s\n", q);
                    goto fail;
                }
                memset(&ai, 0, sizeof(ai));
                prc = tr_player_armor_load(sim, pp, sl, &ai);
                if (prc == TR_TICK_OK)
                    prc = tr_item_set_defaults(sim,&ai, pt);
                if (prc == TR_TICK_OK)
                    prc = tr_player_armor_store(sim, pp, sl, &ai);
                q += used;
                if (*q == ';')
                    q++;
            }
        }
        if (prc == TR_TICK_OK && cfg.probe_cam && sim->ck) {
            /* Main.screenPosition centered on the player (Main.cs
             * ScreenPosition follows myPlayer; a bare probe session leaves
             * the restored (0,0)). One-shot: the dust probes interact with
             * tiles at the spawn, so the cull rectangle Dust.cs:161-165
             * covers them. */
            sim->world.screen_position.x = pp->position.x
                + (float)pp->width / 2.0f
                - (float)sim->world.screen_width / 2.0f;
            sim->world.screen_position.y = pp->position.y
                + (float)pp->height / 2.0f
                - (float)sim->world.screen_height / 2.0f;
        }
        if (prc == TR_TICK_OK && cfg.probe_tiles[0] && sim->ck) {
            tr_world_t *tw = &sim->ck->world;
            int32_t fx0 = (int32_t)(cx / 16.0f);
            int32_t fy0 = (int32_t)((pp->position.y + (float)pp->height - 1.0f) / 16.0f);
            const char *q = cfg.probe_tiles;
            while (*q) {
                int ty = 0, dx = 0, dy = 0, frx = 0, fry = 0, sl = 0, used = 0;
                int got;
                size_t tid;
                got = sscanf(q, "%d@%d,%d:%d,%d,%d%n", &ty, &dx, &dy, &frx,
                             &fry, &sl, &used);
                if (got != 6)
                    got = sscanf(q, "%d@%d,%d:%d,%d%n", &ty, &dx, &dy, &frx,
                                 &fry, &used);
                if (got < 5
                    || fx0 + dx < 0 || fy0 + dy < 0 || fx0 + dx >= tw->width || fy0 + dy >= tw->height) {
                    fprintf(stderr, "FAIL tick=0 probe.tiles entry %s\n", q);
                    goto fail;
                }
                tid = tr_tile_id(tw, fx0 + dx, fy0 + dy);
                tw->tile_type[tid] = (uint16_t)ty;
                tw->state[tid].bits |= TR_STATE_ACTIVE;
                tw->state[tid].frame_x = (int16_t)frx;
                tw->state[tid].frame_y = (int16_t)fry;
                /* Optional 6th field: slope (1-4, TR_STATE_SLOPE encoding). */
                tw->state[tid].bits &= ~(uint32_t)TR_STATE_SLOPE_MASK;
                if (sl != 0)
                    tw->state[tid].bits |= (uint32_t)sl << TR_STATE_SLOPE_SHIFT;
                tr_tick_dirty_xy(fx0 + dx, fy0 + dy);
                q += used;
                if (*q == ';')
                    q++;
            }
        }
        if (prc == TR_TICK_OK && cfg.probe_buffs[0]) {
            const char *q = cfg.probe_buffs;
            while (prc == TR_TICK_OK && *q) {
                int pt = 0, tm = 0, used = 0;
                if (sscanf(q, "%d,%d%n", &pt, &tm, &used) != 2) {
                    fprintf(stderr, "FAIL tick=0 probe.buffs entry %s\n", q);
                    goto fail;
                }
                prc = tr_player_add_buff(sim, pp, pt, tm, 1);
                q += used;
                if (*q == ';')
                    q++;
            }
        }
        if (prc == TR_TICK_OK && cfg.probe_mount >= 0)
            prc = tr_mount_set(sim, pp, cfg.probe_mount, 0);
        if (prc == TR_TICK_OK && cfg.probe_liquid >= 0 && sim->ck) {
            /* Full liquid in every empty tile of a 13 x 6 box around the
             * player (feet row up), each queued with Liquid.AddWater. */
            tr_world_t *lw = &sim->ck->world;
            int32_t ptx = (int32_t)(cx / 16.0f);
            int32_t pty = (int32_t)((pp->position.y + (float)pp->height - 1.0f) / 16.0f);
            for (int32_t lx = ptx - 6; prc == TR_TICK_OK && lx <= ptx + 6; lx++)
                for (int32_t ly = pty - 5; prc == TR_TICK_OK && ly <= pty; ly++) {
                    size_t id;
                    if (lx < 0 || ly < 0 || lx >= lw->width || ly >= lw->height)
                        continue;
                    id = tr_tile_id(lw, lx, ly);
                    if (lw->state[id].bits & TR_STATE_ACTIVE)
                        continue;
                    lw->liquid[id].amount = 255;
                    lw->liquid[id].flags = (uint8_t)((lw->liquid[id].flags & (uint8_t)~TR_LIQUID_TYPE_MASK)
                                                     | (uint8_t)(cfg.probe_liquid & (int)TR_LIQUID_TYPE_MASK));
                    tr_tick_dirty_xy(lx, ly);
                    prc = tr_liquid_add_water(sim, lx, ly);
                }
        }
        if (prc == TR_TICK_OK && (cfg.probe_tile >= 0 || cfg.probe_wall >= 0)) {
            int32_t tx = (int32_t)(cx / 16.0f) + 3;
            int32_t ty = (int32_t)((pp->position.y + (float)pp->height - 1.0f) / 16.0f)
                + cfg.probe_tile_dy;
            if (cfg.probe_tile >= 0 && cfg.probe_tile_clear > 0 && sim->ck) {
                tr_world_t *cw = &sim->ck->world;
                for (int32_t qx = tx; qx <= tx + 1; qx++)
                    for (int32_t qy = ty - cfg.probe_tile_clear + 1; qy <= ty; qy++) {
                        if (qx < 0 || qy < 0 || qx >= cw->width || qy >= cw->height)
                            continue;
                        cw->state[tr_tile_id(cw, qx, qy)].bits &= ~TR_STATE_ACTIVE;
                        tr_tick_mark_tile_dirty(sim->ck, qx, qy);
                    }
            }
            if (cfg.probe_rig >= 0 && cfg.probe_tile == 467 && sim->ck) {
                /* Raw-place the rigged chest: PlaceTile would validate
                 * support and framing, the replace arm only reads
                 * type + frameX (IsChestRigged: frameX / 36 == 4,
                 * WorldGen.cs 25914-25918). */
                tr_world_t *cw = &sim->ck->world;
                size_t rid = tr_tile_id(cw, tx, ty);
                cw->tile_type[rid] = 467;
                cw->state[rid].bits |= TR_STATE_ACTIVE;
                cw->state[rid].frame_x = 36 * 4;
                cw->state[rid].frame_y = 0;
                probe_ptile_x = tx;
                probe_ptile_y = ty;
            } else if (cfg.probe_tile >= 0) {
                prc = tr_tick_place_tile(sim, tx, ty, cfg.probe_tile, 1, 1, sim->world.my_player, 0);
                if (prc == TR_TICK_OK) {
                    probe_ptile_x = tx;
                    probe_ptile_y = ty;
                    prc = tr_item_set_defaults(sim,&pp->inventory[0], 2786);
                }
            } else {
                prc = tr_tick_place_wall(sim, tx, ty - 2, cfg.probe_wall, 1);
                if (prc == TR_TICK_OK)
                    prc = tr_item_set_defaults(sim,&pp->inventory[0], 3522);
            }
            pp->selected_item = 0;
        }
        if (prc == TR_TICK_ERR_UNIMPLEMENTED) {
            fprintf(stderr, "UNIMPLEMENTED tick=0 %s\n", sim->err);
            goto fail;
        }
        if (prc != TR_TICK_OK) {
            fprintf(stderr, "FAIL tick=0 probe setup rc=%d %s\n", prc, sim->err);
            goto fail;
        }
    }
    int32_t aim_x = resume_aim_x;
    int32_t aim_y = resume_aim_y;
    tr_tick_action_t cur_action;
    for (t = resume_tick; t < run_ticks; t++) {
        const tape_rec *rec = &meta.recs[t];
        uint64_t draws;
        uint64_t state;
        char state_hex[17];
        int32_t tick_number = t + 1;

        /* Snapshot of the state after tick t, taken before tick t + 1. */
        if (cfg.snapshot_dir[0] && cfg.snapshot_every > 0 && t > resume_tick
            && t % cfg.snapshot_every == 0) {
            int src = snap_write(sim, &ck, &arena, cfg.snapshot_dir, cfg.tape_dir, t, aim_x, aim_y);
            if (src < 0) {
                fprintf(stderr, "FAIL tick=%d snapshot write\n", (int)t);
                goto fail;
            }
        }
        /* In-memory COW snapshot for pass 2: the child freezes here (it is
         * the whole process state after tick t) and waits on its resume
         * socket; the ring keeps the newest three. */
        if (cfg.snap_every > 0 && t > resume_tick && t % cfg.snap_every == 0) {
            pid_t snap_pid;
            fflush(stdout);
            fflush(stderr);
            snap_pid = fork();
            if (snap_pid == 0) {
                snap_child_serve(t, &cfg, sim, &ck, &arena, &meta, &run_ticks,
                                 &slog, &draws_origin, &rng_out, &rng_gen_out);
                snap_n = 0; /* resumed: this copy continues the tape */
            } else if (snap_pid > 0) {
                if (snap_n == 3) {
                    kill(snap_pids[0], SIGKILL);
                    waitpid(snap_pids[0], NULL, 0);
                    snap_unlink_sock(snap_pids[0]);
                    memmove(snap_pids, snap_pids + 1, 2 * sizeof(*snap_pids));
                    memmove(snap_ticks, snap_ticks + 1, 2 * sizeof(*snap_ticks));
                    snap_n--;
                }
                snap_pids[snap_n] = snap_pid;
                snap_ticks[snap_n] = t;
                snap_n++;
            }
        }
        if (cfg.ck_poison && t > 0) {
            rc = tr_tick_sim_poison(sim, &ck, cfg.ck_poison);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d ck_poison rc=%d %s\n", (int)tick_number, rc,
                        sim->err);
                goto fail;
            }
        }

        draws_before = sim->main_rand.draw_count;
        if (rng_out || cfg.draw_trace) {
            sim->main_rand.call_count = 0;
            sim->main_rand.overflow = 0;
        }
        if (rng_gen_out || cfg.draw_trace) {
            sim->gen_rand.call_count = 0;
            sim->gen_rand.overflow = 0;
        }
        if (slog && (t == 0 || !same_action(&actions[t], &actions[t - 1]))) {
            describe_action(&actions[t], note, sizeof(note));
            tr_tick_statelog_text(slog, tick_number, "input", note);
        }
        tick_t0 = wall_seconds();
        /* LuminiteClientFrame.BeforeTick (0083): the client frame before the
         * tape line. */
        tr_light_log_tick(sim, tick_number);
        rc = tr_client_frame_before_tick(sim, tick_number);
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "%s tick=%d client-frame %s\n",
                    rc == TR_TICK_ERR_UNIMPLEMENTED ? "UNIMPLEMENTED" : "FAIL",
                    (int)tick_number, sim->err);
            if (slog)
                tr_tick_statelog_text(slog, tick_number,
                                      rc == TR_TICK_ERR_UNIMPLEMENTED ? "unimplemented" : "fail",
                                      sim->err);
            goto fail;
        }
        if (cfg.client_ded_world && sim->client.on)
            sim->world.ded_serv = 1;
        {
            /* Oracle 0093: directives, then the npc aim, before ApplyAction. */
            int di;
            for (di = 0; di < g_dir_n; di++) {
                char dn[96];
                if (g_dir_tick[di] != t)
                    continue;
                if (g_dir_kind[di] == DIR_SPAWN_TRAVEL_NPC) {
                    int trc = tr_tick_time_spawn_travel_npc(sim);
                    if (trc != TR_TICK_OK) {
                        fprintf(stderr, "%s tick=%d @%d call WorldGen.SpawnTravelNPC: %s\n",
                                trc == TR_TICK_ERR_UNIMPLEMENTED ? "UNIMPLEMENTED" : "FAIL",
                                (int)tick_number, (int)t, sim->err);
                        goto fail;
                    }
                    if (slog)
                        tr_tick_statelog_text(slog, tick_number, "harness",
                                              "call WorldGen.SpawnTravelNPC");
                    continue;
                }
                if (g_dir_kind[di] == DIR_START_SLIME_RAIN || g_dir_kind[di] == DIR_STOP_SLIME_RAIN) {
                    int start = g_dir_kind[di] == DIR_START_SLIME_RAIN;
                    const char *what = start ? "call Main.StartSlimeRain" : "call Main.StopSlimeRain";
                    int trc = start ? tr_tick_time_start_slime_rain(sim) : tr_tick_time_stop_slime_rain(sim);
                    if (trc != TR_TICK_OK) {
                        fprintf(stderr, "%s tick=%d @%d %s: %s\n",
                                trc == TR_TICK_ERR_UNIMPLEMENTED ? "UNIMPLEMENTED" : "FAIL",
                                (int)tick_number, (int)t, what, sim->err);
                        goto fail;
                    }
                    if (slog)
                        tr_tick_statelog_text(slog, tick_number, "harness", what);
                    continue;
                }
                if (g_dir_kind[di] == DIR_PLAYER_TELEPORT) {
                    const int32_t *a = g_dir_tp[di];
                    int trc = tr_player_teleport_ex(sim, &sim->players[sim->world.my_player],
                                                    (float)a[0], (float)a[1], a[2], a[3]);
                    if (trc != TR_TICK_OK) {
                        fprintf(stderr, "FAIL tick=%d @%d player.teleport: %s\n",
                                (int)tick_number, (int)t, sim->err);
                        goto fail;
                    }
                    if (slog) {
                        snprintf(dn, sizeof(dn), "player.teleport = %d,%d,%d,%d", (int)a[0],
                                 (int)a[1], (int)a[2], (int)a[3]);
                        tr_tick_statelog_text(slog, tick_number, "harness", dn);
                    }
                    continue;
                }
                if (g_dir_slot[di] >= sim->npc_count || !sim->npcs[g_dir_slot[di]].active) {
                    fprintf(stderr, "FAIL tick=%d @%d npc[%d] is not active\n", (int)tick_number,
                            (int)t, (int)g_dir_slot[di]);
                    goto fail;
                }
                if (g_dir_kind[di] == DIR_NPC_TELEPORT) {
                    const int32_t *a = g_dir_tp[di];
                    int trc = tr_npc_teleport(sim, &sim->npcs[g_dir_slot[di]], (float)a[0],
                                              (float)a[1], a[2], a[3]);
                    if (trc != TR_TICK_OK) {
                        fprintf(stderr, "FAIL tick=%d @%d npc[%d].teleport: %s\n",
                                (int)tick_number, (int)t, (int)g_dir_slot[di], sim->err);
                        goto fail;
                    }
                    if (slog) {
                        snprintf(dn, sizeof(dn), "npc[%d].teleport = %d,%d,%d,%d",
                                 (int)g_dir_slot[di], (int)a[0], (int)a[1], (int)a[2],
                                 (int)a[3]);
                        tr_tick_statelog_text(slog, tick_number, "harness", dn);
                    }
                    continue;
                }
                sim->npcs[g_dir_slot[di]].life = g_dir_life[di];
                if (slog) {
                    snprintf(dn, sizeof(dn), "npc[%d].life = %d", (int)g_dir_slot[di],
                             (int)g_dir_life[di]);
                    tr_tick_statelog_text(slog, tick_number, "harness", dn);
                }
            }
        }
        if (t == 0)
            aim_x = INT32_MIN;
        cur_action = actions[t];
        if (cfg.probe && cfg.probe_aim == 1 && probe_npc_slot >= 0)
            cur_action.aim_npc1 = probe_npc_slot + 1;
        if (cfg.probe && (cfg.probe_aim == 2 || cfg.probe_weaken > 0)) {
            const tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            float px = mp->position.x + (float)(mp->width / 2);
            float py = mp->position.y + (float)(mp->height / 2);
            float best = 0.0f;
            int32_t bi = -1;
            for (int32_t k = 0; k < sim->npc_count; k++) {
                tr_tick_npc_t *wn = &sim->npcs[k];
                float dx, dy, d2;
                if (!wn->active || (wn->friendly && !cfg.probe_weaken_town)
                    || wn->life_max <= 5 || wn->dont_take_damage
                    || wn->type == 548)
                    continue;
                if (cfg.probe_weaken > 0 && t >= cfg.probe_weaken_from
                    && wn->life > cfg.probe_weaken)
                    wn->life = cfg.probe_weaken;
                dx = wn->position.x + (float)(wn->width / 2) - px;
                dy = wn->position.y + (float)(wn->height / 2) - py;
                d2 = dx * dx + dy * dy;
                if (bi < 0 || d2 < best) {
                    best = d2;
                    bi = k;
                }
            }
            if (cfg.probe_aim == 2 && bi >= 0)
                cur_action.aim_npc1 = bi + 1;
        }
        if (cur_action.aim_npc1) {
            /* LuminiteTickTape.ApplyAction 0093: the NPC's Center as it stands
             * before this tick, (int) truncation; an inactive NPC keeps the
             * last aim, the first one the player's Center. */
            int32_t an = cur_action.aim_npc1 - 1;
            if (an < sim->npc_count && sim->npcs[an].active) {
                const tr_tick_npc_t *tn = &sim->npcs[an];
                aim_x = (int32_t)(tn->position.x + (float)(tn->width / 2));
                aim_y = (int32_t)(tn->position.y + (float)(tn->height / 2));
            } else if (aim_x == INT32_MIN) {
                const tr_tick_player_t *mp = &sim->players[sim->world.my_player];
                aim_x = (int32_t)(mp->position.x + (float)(mp->width / 2));
                aim_y = (int32_t)(mp->position.y + (float)(mp->height / 2));
            }
            cur_action.mouse_x = aim_x;
            cur_action.mouse_y = aim_y;
        }
        if (cfg.probe && cfg.probe_screen) {
            const tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            sim->world.screen_position.x = mp->position.x + (float)(mp->width / 2)
                - (float)sim->world.screen_width / 2.0f;
            sim->world.screen_position.y = mp->position.y + (float)(mp->height / 2)
                - (float)sim->world.screen_height / 2.0f;
        }
        if (cfg.probe && cfg.probe_kill >= 0 && t == cfg.probe_kill
            && probe_npc_slot >= 0 && probe_npc_slot < sim->npc_count
            && sim->npcs[probe_npc_slot].active) {
            /* Projectile.Damage applies NPC.ApplyInteraction (NPC.cs 61096)
             * before StrikeNPC; checkDead (and DoDeathEvents) run inside the
             * strike, so the interaction must land first. */
            int krc = tr_npc_combat_player_interaction(
                sim, &sim->npcs[probe_npc_slot], sim->world.my_player);
            if (krc == TR_TICK_OK)
                krc = tr_npc_strike_npc(sim, &sim->npcs[probe_npc_slot], 9999,
                                        1, 0, 0.0f, 0);
            if (krc != TR_TICK_OK)
                fprintf(stderr, "probe kill rc=%d %s\n", krc, sim->err);
        }
        if (cfg.probe && cfg.probe_hit >= 0 && t == 1
            && probe_npc_slot >= 0 && probe_npc_slot < sim->npc_count
            && sim->npcs[probe_npc_slot].active) {
            /* Same ApplyInteraction-then-StrikeNPC order as probe.kill, but
             * with probe damage so the NPC survives (living VanillaHitEffect
             * arms, NPC.cs 66064). */
            int krc = tr_npc_combat_player_interaction(
                sim, &sim->npcs[probe_npc_slot], sim->world.my_player);
            if (krc == TR_TICK_OK)
                krc = tr_npc_strike_npc(sim, &sim->npcs[probe_npc_slot],
                                        cfg.probe_hit, 1, 0, 0.0f, 0);
            if (krc != TR_TICK_OK)
                fprintf(stderr, "probe hit rc=%d %s\n", krc, sim->err);
        }
        if (cfg.probe && cfg.probe_pound >= 0 && probe_ptile_x >= 0
            && (t == cfg.probe_pound || t == cfg.probe_pound + 1)) {
            /* Port-only KillTile(fail: true, effectOnly: true) on the probe
             * tile, the hammer path (SlopeTile/PoundTile, WorldGen.cs
             * 59826/59855); two calls so the mannequin arms run twice. */
            int lrc = tr_tick_kill_tile_effect_only(sim, probe_ptile_x, probe_ptile_y);
            if (slog) {
                char dn[96];
                snprintf(dn, sizeof(dn), "probe.pound rc=%d", lrc);
                tr_tick_statelog_text(slog, tick_number, "harness", dn);
            }
            if (lrc != TR_TICK_OK)
                fprintf(stderr, "probe pound rc=%d %s\n", lrc, sim->err);
        }
        if (cfg.probe && cfg.probe_rig >= 0 && probe_ptile_x >= 0
            && (t == cfg.probe_rig || t == cfg.probe_rig + 1)) {
            /* Port-only ReplaceTile(21) over the rigged 467 (WorldGen.cs
             * 45391-45397); the second call sees the already-replaced tile
             * and takes the not-rigged path. */
            int ok = 0;
            int lrc = tr_tick_replace_tile(sim, probe_ptile_x, probe_ptile_y, 21, 0, &ok);
            if (slog) {
                char dn[96];
                snprintf(dn, sizeof(dn), "probe.rig rc=%d ok=%d", lrc, ok);
                tr_tick_statelog_text(slog, tick_number, "harness", dn);
            }
            if (lrc != TR_TICK_OK)
                fprintf(stderr, "probe rig rc=%d %s\n", lrc, sim->err);
        }
        if (cfg.probe && cfg.probe_kinst >= 0 && t == cfg.probe_kinst
            && probe_npc_slot >= 0 && probe_npc_slot < sim->npc_count
            && sim->npcs[probe_npc_slot].active) {
            /* Same ApplyInteraction-then-StrikeNPC order as probe.kill, but
             * through StrikeNPC(HitInfo) with InstantKill set so the
             * instantKill-only VanillaHitEffect arms run. */
            tr_npc_hit_info_t hi;

            memset(&hi, 0, sizeof(hi));
            hi.damage = 9999;
            hi.hit_direction = 1;
            hi.instant_kill = 1;
            int krc = tr_npc_combat_player_interaction(
                sim, &sim->npcs[probe_npc_slot], sim->world.my_player);
            if (krc == TR_TICK_OK)
                krc = tr_npc_strike_npc_hit(sim, probe_npc_slot, &hi, 0, 0,
                                            NULL);
            if (krc != TR_TICK_OK)
                fprintf(stderr, "probe kinst rc=%d %s\n", krc, sim->err);
        }
        if (cfg.probe && cfg.probe_dresser > 0 && t == cfg.probe_dresser - 1) {
            /* Lay the dresser tiles the tick before the clicks: an earlier
             * placement gets mined by the tape's own tool swings. The aim
             * pixel is the middle bottom tile, from the same base the
             * placement uses (player center x, feet-bottom y). */
            tr_world_t *tw = &sim->ck->world;
            const tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            int32_t fx0 = (int32_t)((mp->position.x + (float)(mp->width / 2)) / 16.0f);
            int32_t fy0 = (int32_t)((mp->position.y + (float)mp->height - 1.0f) / 16.0f);
            int k;
            for (k = 0; k < 6; k++) {
                int32_t ax = fx0 + 3 + k % 3;
                int32_t ay = fy0 - 2 + k / 3;
                size_t tid = tr_tile_id(tw, ax, ay);
                tw->tile_type[tid] = 88;
                tw->state[tid].bits |= 1;
                tw->state[tid].frame_x = (int16_t)(k % 3 * 18);
                tw->state[tid].frame_y = (int16_t)(k / 3 * 18);
                tr_tick_dirty_xy(ax, ay);
            }
            probe_dresser_x = (fx0 + 4) * 16 + 8;
            probe_dresser_y = (fy0 - 1) * 16 + 8;
        }
        if (cfg.probe && cfg.probe_dresser > 0 && t >= cfg.probe_dresser
            && t <= cfg.probe_dresser + 11) {
            /* Port-only: right-click the bottom row of the dresser
             * probe.tiles lays at feet +(3..5, -2..-1) (the middle bottom
             * tile, frameX 18 / frameY 18), aimed from tick 0. The tape
             * mouse is screen-relative (Main.tileTargetX =
             * (mouseX + screenPosition.X) / 16, Player.cs 14227), so
             * subtract the screen position at the click. The press pulses
             * every other tick: TileInteractionsUse only fires while
             * releaseUseTile (Player.cs 25992), i.e. on the first press
             * tick after a release. */
            memset(&cur_action, 0, sizeof(cur_action));
            /* The action mouse is a world pixel: ApplyAction stores it raw,
             * client_frame_after_action subtracts screenPosition and the
             * player update adds it back (Player.cs 14227). */
            cur_action.mouse_x = probe_dresser_x;
            cur_action.mouse_y = probe_dresser_y;
            cur_action.interact = (uint8_t)(((t - cfg.probe_dresser) % 2) == 0);
        }
        if (cfg.probe && cfg.probe_dresser > 0 && t >= cfg.probe_dresser + 20
            && t <= cfg.probe_dresser + 31) {
            /* Top row clicks: the chest-like branch, whose head runs
             * Main.CancelClothesWindow(quiet: true) (Player.cs:26590). */
            memset(&cur_action, 0, sizeof(cur_action));
            cur_action.mouse_x = probe_dresser_x;
            cur_action.mouse_y = probe_dresser_y - 16;
            cur_action.interact = (uint8_t)(((t - cfg.probe_dresser) % 2) == 0);
        }
        if (cfg.probe && cfg.probe_tileuse[0]) {
            /* Port-only tile right-click, the dresser pattern: the tile is
             * laid the tick before the clicks so the tape's own tool swings
             * cannot mine it. Chest-family types get the 2x2 with frames
             * 0/18, everything else a single plain tile. */
            int utype = 0, uticks = 0;
            tr_world_t *tw = &sim->ck->world;
            const tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            int32_t fx0 = (int32_t)((mp->position.x + (float)(mp->width / 2)) / 16.0f);
            int32_t fy0 = (int32_t)((mp->position.y + (float)mp->height - 1.0f) / 16.0f);
            if (sscanf(cfg.probe_tileuse, "%d@%d", &utype, &uticks) != 2 || uticks <= 1
                || fx0 + 3 < 0 || fy0 - 3 < 0 || fx0 + 8 >= tw->width
                || fy0 - 1 >= tw->height) {
                fprintf(stderr, "FAIL probe.tileuse entry %s\n", cfg.probe_tileuse);
                goto fail;
            }
            if (t == uticks - 1) {
                /* 335 firework box, 338 fireworks launcher, 510/511: 2x2
                 * frames 0/18 (Player.cs 26130, 26156, 26716 read
                 * frameX % 36 / 18 and frameY). Sign 55 is the same 2x2
                 * shape (Sign.ReadSign reads frameX/18 % 2, Sign.cs 29). */
                int wide = (utype == 21 || utype == 467 || utype == 335
                            || utype == 338 || utype == 510 || utype == 511
                            || utype == 55);
                int locked_door = (utype == 10);
                int launcher = (utype == 212);
                int cannon = (utype == 209 || utype == -209);
                int bunny = (utype == -209);
                int k;
                int kn = wide ? 4 : (locked_door ? 3
                                : launcher ? 9 : cannon ? 12 : 1);
                for (k = 0; k < kn; k++) {
                    int32_t ax = fx0 + 3 + (wide ? k % 2
                                             : launcher ? k % 3
                                             : cannon ? k % 4 : 0);
                    int32_t ay = fy0 - 2 + (wide ? k / 2 : 1)
                        - (locked_door ? 2 - k : 0)
                        - (launcher ? 2 - k / 3 : 0)
                        - (cannon ? 2 - k / 4 : 0);
                    size_t tid = tr_tile_id(tw, ax, ay);
                    /* Negative type lays the plain cannon as a bunny cannon
                     * (frameX/72 = 3) at aim row 4 (frameY/54 = 4): the only
                     * interactive variant that fires (Player.cs 26693-26699). */
                    tw->tile_type[tid] = (uint16_t)(bunny ? 209 : utype);
                    tw->state[tid].bits |= TR_STATE_ACTIVE;
                    tw->state[tid].frame_x = (int16_t)(wide ? k % 2 * 18
                                                          : launcher ? k % 3 * 18
                                                          : cannon ? (bunny ? 216 + k % 4 * 18 : 0) : 0);
                    tw->state[tid].frame_y = (int16_t)(wide ? k / 2 * 18
                                                          : locked_door ? 594 + k * 18
                                                          : launcher ? k / 3 * 18
                                                          : cannon ? (bunny ? 216 + k / 4 * 18 : k / 4 * 18) : 0);
                    tr_tick_dirty_xy(ax, ay);
                }
                probe_tileuse_x = (fx0 + 3 + (cannon ? 1 : 0)) * 16 + 8;
                probe_tileuse_y = (fy0 - 1) * 16 + 8;
                probe_tileuse_t = uticks;
            }
        }
        if (cfg.probe && probe_tileuse_t >= 0 && t >= probe_tileuse_t
            && t <= probe_tileuse_t + 11) {
            /* Port-only right-clicks on a probe.tiles object, press pulses
             * every other tick (releaseUseTile, Player.cs:25992). */
            memset(&cur_action, 0, sizeof(cur_action));
            /* World-pixel mouse, the dresser pattern (see above). */
            cur_action.mouse_x = probe_tileuse_x;
            cur_action.mouse_y = probe_tileuse_y;
            cur_action.interact = (uint8_t)(((t - probe_tileuse_t) % 2) == 0);
        }
        if (cfg.probe && cfg.probe_golf > 0 && t == cfg.probe_golf - 1) {
            /* Lay a golf tee (494) 3 tiles right of the centre, one row above
             * the feet, grounded on the row below (494 needs support; a
             * floating tile is torn out by the world tick). */
            tr_world_t *tw = &sim->ck->world;
            const tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            int32_t fx0 = (int32_t)((mp->position.x + (float)(mp->width / 2)) / 16.0f);
            int32_t fy0 = (int32_t)((mp->position.y + (float)mp->height - 1.0f) / 16.0f);
            int32_t ax = fx0 + 3, ay = fy0 - 1;
            size_t tid;
            if (ax < 0 || ay < 0 || ax >= tw->width || ay >= tw->height) {
                fprintf(stderr, "FAIL probe.golf tile (%d,%d)\n", ax, ay);
                goto fail;
            }
            tid = tr_tile_id(tw, ax, ay);
            tw->tile_type[tid] = 494;
            tw->state[tid].bits |= TR_STATE_ACTIVE;
            tw->state[tid].frame_x = 0;
            tw->state[tid].frame_y = 0;
            tr_tick_dirty_xy(ax, ay);
            probe_golf_x = ax * 16 + 8;
            probe_golf_y = ay * 16 + 8;
        }
        if (cfg.probe && cfg.probe_golf > 0 && t >= cfg.probe_golf
            && t <= cfg.probe_golf + 11) {
            /* Port-only left-clicks on the tee with the mouse parked on it,
             * press pulses every other tick (ItemCheck, Player.cs:24216). */
            memset(&cur_action, 0, sizeof(cur_action));
            /* World-pixel mouse, the dresser pattern (see above). */
            cur_action.mouse_x = probe_golf_x;
            cur_action.mouse_y = probe_golf_y;
            cur_action.mouse_left = (uint8_t)(((t - cfg.probe_golf) % 2) == 0);
        }
        if (cfg.probe && cfg.probe_orb > 0 && t == cfg.probe_orb - 1) {
            /* Lay a 2x2 shadow orb (31) 3-4 tiles right of the centre, on the
             * two rows above the feet, grounded on the row below, and put a
             * Solar Flare Pickaxe in slot 0 (the probe.tile pattern). */
            tr_world_t *tw = &sim->ck->world;
            tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            int32_t fx0 = (int32_t)((mp->position.x + (float)(mp->width / 2)) / 16.0f);
            int32_t fy0 = (int32_t)((mp->position.y + (float)mp->height - 1.0f) / 16.0f);
            int32_t ax, ay, k;
            if (fx0 + 4 < 0 || fy0 - 2 < 0 || fx0 + 4 >= tw->width
                || fy0 - 1 >= tw->height) {
                fprintf(stderr, "FAIL probe.orb tile (%d,%d)\n", fx0 + 3, fy0 - 2);
                goto fail;
            }
            for (k = 0; k < 4; k++) {
                size_t tid;
                ax = fx0 + 3 + k % 2;
                ay = fy0 - 2 + k / 2;
                tid = tr_tile_id(tw, ax, ay);
                tw->tile_type[tid] = 31;
                tw->state[tid].bits |= TR_STATE_ACTIVE;
                tw->state[tid].frame_x = (int16_t)(k % 2 * 18);
                tw->state[tid].frame_y = (int16_t)(k / 2 * 18);
                tr_tick_dirty_xy(ax, ay);
            }
            int orc = tr_item_set_defaults(sim,&mp->inventory[0], 367);
            if (orc != TR_TICK_OK) {
                fprintf(stderr, "FAIL probe.orb pickaxe rc=%d %s\n", orc, sim->err);
                goto fail;
            }
            mp->selected_item = 0;
            probe_orb_x = (fx0 + 3) * 16 + 8;
            probe_orb_y = (fy0 - 2) * 16 + 8;
        }
        if (cfg.probe && cfg.probe_orb > 0 && t >= cfg.probe_orb
            && t <= cfg.probe_orb + 11) {
            /* Port-only left-clicks on the orb with the mouse parked on it,
             * press pulses every other tick (ItemCheck, Player.cs:24216). */
            memset(&cur_action, 0, sizeof(cur_action));
            /* The tape mouse is screen-relative (Main.tileTargetX =
             * (mouseX + screenPosition.X) / 16, Player.cs:14227) and the
             * screen is the probe.screen player-centered pin above. */
            cur_action.mouse_x = probe_orb_x
                - (int32_t)sim->world.screen_position.x;
            cur_action.mouse_y = probe_orb_y
                - (int32_t)sim->world.screen_position.y;
            cur_action.mouse_left = (uint8_t)(((t - cfg.probe_orb) % 2) == 0);
        }
        if (cfg.probe && cfg.probe_drop >= 0 && t >= cfg.probe_drop) {
            /* Port-only throw press: the drop fires on the first press tick
             * after a release (releaseThrow, Player.cs:21067-21070). The
             * throw key also enables the FilmQuickKeys strip, which is what
             * runs dropItemCheck in the full update. Slot 0 stays selected
             * so a probe bobber (aiStyle 61 needs a held pole) survives. */
            sim->film_quick_keys = 1;
            memset(&cur_action, 0, sizeof(cur_action));
            cur_action.selected_item = 0;
            cur_action.throw_key = (uint8_t)(((t - cfg.probe_drop) % 2) == 0);
            /* With probe.invui the same pulse right-clicks, so the drop
             * condition's mouse-right clause (Player.cs:3591) runs. */
            if (cfg.probe_invui)
                cur_action.mouse_right = cur_action.throw_key;
        }
        if (cfg.probe && cfg.probe_place >= 0 && t == cfg.probe_place - 1) {
            /* Clear the target box and lay a dirt floor the tick before the
             * clicks (the tape's own tool swings mine earlier placements). */
            tr_world_t *tw = &sim->ck->world;
            const tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            int32_t fx0 = (int32_t)((mp->position.x + (float)(mp->width / 2)) / 16.0f);
            int32_t fy0 = (int32_t)((mp->position.y + (float)mp->height - 1.0f) / 16.0f);
            int32_t ax;
            int32_t ay;
            for (ax = fx0 + 1; ax <= fx0 + 4; ax++) {
                for (ay = fy0 - 4; ay <= fy0 - 1; ay++) {
                    size_t tid = tr_tile_id(tw, ax, ay);
                    tw->state[tid].bits &= ~(uint32_t)1;
                    tw->state[tid].frame_x = 0;
                    tw->state[tid].frame_y = 0;
                    tr_tick_dirty_xy(ax, ay);
                }
                ay = fy0;
                tw->tile_type[tr_tile_id(tw, ax, ay)] = 1;
                tw->state[tr_tile_id(tw, ax, ay)].bits |= 1;
                tr_tick_dirty_xy(ax, ay);
            }
        }
        if (cfg.probe && cfg.probe_place >= 0 && t >= cfg.probe_place
            && t <= cfg.probe_place + 40) {
            /* Left-click pulses on feet +(2, -1); the tape mouse is
             * screen-relative (Main.tileTargetX = (mouseX +
             * screenPosition.X) / 16, Player.cs:14227). */
            const tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            int32_t fx0 = (int32_t)((mp->position.x + (float)(mp->width / 2)) / 16.0f);
            int32_t fy0 = (int32_t)((mp->position.y + (float)mp->height - 1.0f) / 16.0f);
            memset(&cur_action, 0, sizeof(cur_action));
            /* Camera follows the player (probe.cam's Main.screenPosition
             * centering, recomputed per tick). */
            sim->world.screen_position.x = mp->position.x
                + (float)mp->width / 2.0f
                - (float)sim->world.screen_width / 2.0f;
            sim->world.screen_position.y = mp->position.y
                + (float)mp->height / 2.0f
                - (float)sim->world.screen_height / 2.0f;
            /* World-pixel mouse, the dresser pattern (see above); the
             * camera pin above keeps screenPosition player-centered like
             * the oracle's per-tick recompute. */
            cur_action.mouse_x = (int32_t)((float)((fx0 + 2) * 16 + 8));
            cur_action.mouse_y = (int32_t)((float)((fy0 - 1) * 16 + 8));
            cur_action.mouse_left = (uint8_t)(((t - cfg.probe_place) % 2) == 0);
            cur_action.selected_item = 0;
        }
        if (cfg.probe && cfg.probe_walk >= 0 && t >= cfg.probe_walk) {
            /* Port-only held controlRight so the player walks. */
            cur_action.right = 1;
        }
        tprof_begin(TPROF_APPLY);
        rc = tr_tick_apply_action(sim, &cur_action);
        tprof_end(TPROF_APPLY);
        if (cfg.probe && cfg.probe_ctrlinv >= 0 && t >= cfg.probe_ctrlinv) {
            /* ApplyAction hardwires controlInv = 0 (the tape has no
             * inventory key), so poke after it: the forced pair drives the
             * ported TryOpeningInGameOptionsBasedOnInput arms on the first
             * dead tick (releaseInventory 1 -> Open(), Player.cs:14682). */
            sim->players[sim->world.my_player].control_inv = 1;
            sim->players[sim->world.my_player].release_inventory = 1;
        }
        if (cfg.probe && cfg.probe_dash >= 0) {
            /* Port-only dash state: dashType N with dashDelay -1, a dash
             * already started (KeyDoubleTap callers, Player.cs:20728). */
            sim->players[sim->world.my_player].dash = cfg.probe_dash;
            sim->players[sim->world.my_player].dash_type = cfg.probe_dash;
            sim->players[sim->world.my_player].dash_delay = -1;
        }
        if (cfg.probe && cfg.probe_forbid) {
            /* Port-only Forbidden armor set: setForbidden 1 with the
             * cooldown unlocked, the harness film_double_tap switch (strip
             * 0119, LuminiteTickHarness.ApplyFilmDoubleTap), and a held down
             * tap with the double-tap timer armed so the m == 0 (down) arm
             * fires every tick (Player.cs:20728-20772, 47291-47298). The
             * rest point is seeded at the player's feet center: the tape's
             * camera sits near world origin, so MinionRestTargetAim's
             * Distance <= 1000 gate rejects the crosshair and would never
             * move the rest point (Player.cs:47489). */
            tr_tick_player_t *fp = &sim->players[sim->world.my_player];
            sim->film_double_tap = 1;
            fp->set_forbidden = 1;
            fp->set_forbidden_cooldown_locked = 0;
            fp->control_down = 1;
            fp->release_down = 1;
            fp->double_tap_cardinal_timer[0] = 15;
            fp->minion_rest_target_point.x =
                fp->position.x + (float)fp->width / 2.0f;
            fp->minion_rest_target_point.y = fp->position.y + (float)fp->height;
        }
        if (cfg.probe && cfg.probe_shimmer) {
            /* Port-only Shimmering debuff, re-added every tick because the
             * arm itself DelBuffs it when the player is airborne over
             * non-solid tiles (Player.cs:9642-9645); AddBuff 353/60 as the
             * shimmer pool leaves it (buffTime 60, Player.cs:9637). */
            rc = tr_player_add_buff(sim, &sim->players[sim->world.my_player],
                                    353, 60, 1);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d probe shimmer %s\n",
                        (int)tick_number, sim->err);
                goto fail;
            }
        }
        if (cfg.probe && cfg.probe_mouth >= 0) {
            /* Port-only food/drink use: SetDefaults the held item with
             * itemAnimation armed, then the food/drink particle emitters
             * run directly (they fire on every use tick of ItemCheck;
             * itemAnimation < 1 returns early, Player.cs:36397/36413). The
             * probe is the caller, as with probe.chest. */
            tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            rc = tr_item_set_defaults(sim,&mp->inventory[0], cfg.probe_mouth);
            if (rc == TR_TICK_OK) {
                mp->selected_item = 0;
                mp->item_animation = 20;
                rc = tr_player_item_emit_food_particles(sim, mp,
                                                        &mp->inventory[0]);
            }
            if (rc == TR_TICK_OK)
                rc = tr_player_item_emit_drink_particles(sim, mp,
                                                         &mp->inventory[0]);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d probe mouth %s\n",
                        (int)tick_number, sim->err);
                goto fail;
            }
        }
        if (cfg.probe && cfg.probe_mench >= 0 && probe_npc_slot >= 0
            && probe_npc_slot < sim->npc_count
            && sim->npcs[probe_npc_slot].active) {
            /* Port-only melee-enchant on-hit: SetDefaults the held item,
             * re-arm the spawn flag (ItemCheck_OwnerOnlyCode arms it at
             * itemAnimation max, Player.cs:36252-36256), and call
             * ApplyNPCOnHitEffects directly against the probe NPC. The
             * itemRectangle stand-in is the player's hitbox (the 5094/795
             * arms never read it). The probe is the caller, as with
             * probe.chest. */
            tr_tick_player_t *mp = &sim->players[sim->world.my_player];
            rc = tr_item_set_defaults(sim,&mp->inventory[0], cfg.probe_mench);
            if (rc == TR_TICK_OK) {
                mp->selected_item = 0;
                mp->melee_enchant = (uint8_t)cfg.probe_mench_ench;
                if (cfg.probe_mench == 5094)
                    mp->spawn_tentacle_spikes = 1;
                if (cfg.probe_mench == 795)
                    mp->spawn_blood_butcherer = 1;
                rc = tr_player_melee_apply_npc_on_hit_effects(
                    sim, mp, &mp->inventory[0],
                    (int32_t)mp->position.x, (int32_t)mp->position.y,
                    mp->width, mp->height, 10, 1.0f, probe_npc_slot, 10, 10);
                /* Deactivate the spawned javelin (971/975): its aiStyle 113
                 * update is the npc lane's file and the stuck-dust arm
                 * (Projectile.cs 26632) is unported there. The probe only
                 * needs the on-hit side effects. */
                for (int32_t pi = 0; rc == TR_TICK_OK
                     && pi < TR_TICK_SIM_PROJECTILE_CAP; pi++) {
                    if (sim->projectiles[pi].active
                        && sim->projectiles[pi].owner == mp->who_am_i
                        && (sim->projectiles[pi].type == 971
                            || sim->projectiles[pi].type == 975))
                        sim->projectiles[pi].active = 0;
                }
            }
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d probe mench %s\n",
                        (int)tick_number, sim->err);
                goto fail;
            }
        }
        if (cfg.probe && (cfg.probe_frozen || cfg.probe_rocket)) {
            /* Port-only wing states for the isolated player.Wings phase (the
             * full player_update has its own copy of the block,
             * player_update_full.c): 1 = frozen, 2 = webbed, 3 = stoned
             * (Player.cs:22321); rocket forces rocketBoots 1 with rocketTime
             * re-armed at rocketTimeMax (Player.cs:1936) every tick — pair
             * with probe.armor="3,492" (Demon Wings, wingSlot 1) for
             * wingsLogic, and the one-shot 3-tile lift makes velocity.Y != 0
             * real (the tape spawns the player on the ground). The probe is
             * the caller, as with probe.chest. */
            tr_tick_player_t *wp = &sim->players[sim->world.my_player];
            if (cfg.probe_frozen) {
                wp->frozen = (cfg.probe_frozen == 1);
                wp->webbed = (cfg.probe_frozen == 2);
                wp->stoned = (cfg.probe_frozen == 3);
            }
            if (cfg.probe_rocket) {
                wp->rocket_boots = 1;
                wp->rocket_time = 7;
                if (!cfg.probe_rocket_lifted) {
                    cfg.probe_rocket_lifted = 1;
                    wp->position.y -= 48.0f;
                }
            }
            rc = tr_player_wings(sim, sim->world.my_player);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d probe wings %s\n",
                        (int)tick_number, sim->err);
                goto fail;
            }
        }
        if (cfg.probe && cfg.probe_guide >= 0) {
            /* Port-only guide hover item (Recipe.FindRecipes Recipe.cs:455).
             * The crafting window calls FindRecipes every open tick
             * (Main.DrawInventory), which the tape has no UI for — the probe
             * calls it directly with the override in place. */
            sim->guide_item_override = cfg.probe_guide;
            tr_recipe_find_recipes(sim, &sim->players[sim->world.my_player]);
        }
        if (cfg.probe && cfg.probe_qbuff) {
            /* Port-only QuickBuff hotkey, called directly every tick (the
             * film quickbuff action, strip 0081, never appears in existing
             * strips). probe.qbuff_mana forces inventory slot 0's item.mana
             * so the QuickBuff CheckMana arm runs (Player.cs:4085-4098; no
             * vanilla non-summon item has mana > 0 and buffType > 0). */
            tr_tick_player_t *qp = &sim->players[sim->world.my_player];
            if (cfg.probe_qbuff_mana > 0)
                qp->inventory[0].mana = cfg.probe_qbuff_mana;
            rc = tr_tick_player_quick_buff(sim, sim->world.my_player);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d probe qbuff %s\n",
                        (int)tick_number, sim->err);
                goto fail;
            }
        }
        if (cfg.probe && cfg.probe_hunger) {
            /* Port-only hunger reset: re-add the Peckish debuff (332) and
             * call TryToResetHungerToNeutral directly (the food-use tail,
             * item_consume.c:1169 / Player.cs:42607-42616); the probe is
             * the caller, as with probe.chest. */
            tr_tick_player_t *hp = &sim->players[sim->world.my_player];
            rc = tr_player_add_buff(sim, hp, 332, 100, 1);
            if (rc == TR_TICK_OK)
                rc = tr_player_try_to_reset_hunger(sim, hp);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d probe hunger %s\n",
                        (int)tick_number, sim->err);
                goto fail;
            }
        }
        if (cfg.probe && cfg.probe_equips) {
            /* Port-only UpdateEquips / UpdateArmorSets phase calls (no
             * existing recording's phase list reaches the equips phases).
             * The probe is the caller, as with probe.chest; pair with
             * probe.armor for the equipped arms (Player.cs:10500). The
             * head/body/legs sync mirrors UpdateArmorType
             * (player_update_full.c:5651, Player.cs:10461). */
            tr_tick_player_t *xp = &sim->players[sim->world.my_player];
            xp->head = xp->armor_head_slot[0];
            xp->body = xp->armor_body_slot[1];
            xp->legs = xp->armor_leg_slot[2];
            rc = tr_tick_player_update_equips(sim, sim->world.my_player);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d probe equips %s\n",
                        (int)tick_number, sim->err);
                goto fail;
            }
            rc = tr_tick_player_update_armor_sets(sim, sim->world.my_player);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d probe armor sets %s\n",
                        (int)tick_number, sim->err);
                goto fail;
            }
        }
        if (cfg.probe && cfg.probe_ejump >= 0) {
            /* Port-only extra jump N: force Enabled + Available every tick
             * and run the ExtraJumpLoader phases directly (ProcessJumps
             * ExtraJumpLoader.cs:145, UpdateHorizontalSpeeds :125,
             * JumpVisuals :134). The probe is the caller, as with
             * probe.chest; index 3 (SantankMountJump) has no other reach. */
            tr_tick_player_t *ep = &sim->players[sim->world.my_player];
            if (cfg.probe_ejump < 0
                || cfg.probe_ejump >= (int32_t)(sizeof(ep->extra_jumps)
                                                / sizeof(ep->extra_jumps[0]))) {
                fprintf(stderr, "FAIL probe.ejump %d out of range\n",
                        (int)cfg.probe_ejump);
                goto fail;
            }
            ep->extra_jumps[cfg.probe_ejump].enabled = 1;
            ep->extra_jumps[cfg.probe_ejump].available = 1;
            ep->extra_jumps[cfg.probe_ejump].active = 0;
            rc = tr_player_process_extra_jumps(sim, ep);
            if (rc == TR_TICK_OK)
                rc = tr_player_extra_jump_horizontal_speeds(sim, ep);
            if (rc == TR_TICK_OK)
                rc = tr_player_extra_jump_visuals(sim, ep);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d probe ejump %s\n",
                        (int)tick_number, sim->err);
                goto fail;
            }
        }
        if (cfg.probe && cfg.probe_sleep) {
            /* Port-only sleeping state, forced every tick (UpdateState may
             * StopSleeping with no bed tile). Values match StartSleeping on
             * a real bed: sleepingIndex >= 0, nonzero visualOffsetOfBedBase
             * (PlayerSleepingHelper.cs 125-158) and the rotation from
             * SetIsSleepingAndAdjustPlayerRotation (PlayerSleepingHelper.cs
             * 52-58). */
            tr_tick_player_t *sl = &sim->players[sim->world.my_player];
            sl->sleeping.is_sleeping = 1;
            sl->sleeping.sleeping_index = 1;
            sl->sleeping.visual_offset_of_bed_base.x = 16.0f;
            sl->sleeping.visual_offset_of_bed_base.y = 0.0f;
            sl->full_rotation = 1.5707964f * (float)(-sl->direction);
            /* Movement keys would StopSleeping (UpdateState
             * PlayerSleepingHelper.cs 88-92); the probe holds none. */
            sl->control_left = 0;
            sl->control_right = 0;
            sl->control_up = 0;
            sl->control_down = 0;
            sl->control_jump = 0;
            if (sim->ck) {
                /* UpdateState re-checks GetSleepingTargetInfo at
                 * (Bottom + (0,-2)) every tick, so the probe keeps a bed
                 * tile (type 79, a right-facing bed column, frameX 90 /
                 * frameY 18) under the player's feet: sleeping_target_info
                 * reads it as variant 1, direction 1. */
                tr_world_t *tw = &sim->ck->world;
                int32_t bx = (int32_t)((sl->position.x + (float)(sl->width / 2)) / 16.0f);
                int32_t by = (int32_t)((sl->position.y + (float)sl->height - 2.0f) / 16.0f);
                if (bx >= 0 && by >= 0 && bx < tw->width && by < tw->height) {
                    size_t tid = tr_tile_id(tw, bx, by);
                    tw->tile_type[tid] = 79;
                    tw->state[tid].bits |= TR_STATE_ACTIVE;
                    tw->state[tid].frame_x = 90;
                    tw->state[tid].frame_y = 18;
                    tr_tick_dirty_xy(bx, by);
                }
            }
        }
        if (cfg.probe && cfg.probe_chest) {
            /* Port-only open portable chest, as Main.TryInteractingWith
             * MoneyTrough / TryInteractingWithVoidLens leave the player
             * (chest -2 / -5 with the tracker Set, Main.cs 31690+): forced
             * every tick so HandleBeingInChestRange runs its projectile
             * arms (Player.cs:24950). The projectile spawns once, at the
             * player, as the item use would. */
            tr_tick_player_t *cp = &sim->players[sim->world.my_player];
            int32_t forced_chest = (cfg.probe_chest == 5 || cfg.probe_chest == 15) ? -5 : -2;
            if (cfg.probe_chest != 6 && cfg.probe_chest != 15
                && cfg.probe_chest_proj == -1) {
                int32_t pslot = -1;
                int32_t ptype = (forced_chest == -5) ? 734 : 525;
                if (tr_projectile_new(sim, cp->position.x + (float)cp->width / 2.0f,
                                      cp->position.y, 0.0f, 0.0f, ptype, 0, 0.0f,
                                      sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                      &pslot) == TR_TICK_OK && pslot >= 0)
                    cfg.probe_chest_proj = pslot;
                else
                    cfg.probe_chest_proj = -2; /* spawn failed, don't retry */
            }
            if (cfg.probe_chest == 6 || cfg.probe_chest == 15
                || cfg.probe_chest_proj == -2) {
                /* Track an inactive slot: the close arm (Player.cs:24955). */
                int32_t i;
                cfg.probe_chest_proj = -2;
                for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
                    if (!sim->projectiles[i].active) {
                        cfg.probe_chest_proj = i;
                        break;
                    }
                }
            }
            if (cfg.probe_chest_proj >= 0) {
                cp->chest = forced_chest;
                if (forced_chest == -5)
                    sim->void_lens_index[sim->world.my_player] = cfg.probe_chest_proj;
                else
                    sim->piggy_tracker_index[sim->world.my_player] = cfg.probe_chest_proj;
                /* The full player_update has no HandleBeingInChestRange call
                 * site (Player.cs:21107 runs it from the census strips); the
                 * probe is the caller, as with probe.guide. */
                tr_tick_player_handle_being_in_chest_range(sim,
                                                           sim->world.my_player);
            }
        }
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "FAIL tick=%d apply-action %s\n", (int)tick_number,
                    sim->err);
            goto fail;
        }
        tr_client_frame_after_action(sim, actions[t].mouse_left || actions[t].use,
                                     actions[t].mouse_right || actions[t].interact);
        rc = tr_tick_run_in_world(sim);
        if (rc == TR_TICK_ERR_UNIMPLEMENTED) {
            fprintf(stderr, "UNIMPLEMENTED tick=%d %s\n", (int)tick_number,
                    sim->err);
            if (slog)
                tr_tick_statelog_text(slog, tick_number, "unimplemented", sim->err);
            elapsed = wall_seconds() - t0;
            fprintf(stderr, "tape_stop tick=%d wall_s=%.4f\n", (int)tick_number,
                    elapsed);
            goto fail;
        }
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "FAIL tick=%d phase-run rc=%d %s\n",
                    (int)tick_number, rc, sim->err);
            if (slog)
                tr_tick_statelog_text(slog, tick_number, "fail", sim->err);
            goto fail;
        }
        /* Oracle 0099 after the tick (tick_env te_fence, the critter
         * despawn). */
        if (meta.arena_fence > 0) {
            tr_tick_player_t *fp = &sim->players[sim->world.my_player];
            float lo = (float)((meta.arena_fence_x > 0 ? meta.arena_fence_x : sim->world.spawn_tile_x) - meta.arena_fence) * 16.0f;
            float hi = (float)((meta.arena_fence_x > 0 ? meta.arena_fence_x : sim->world.spawn_tile_x) + meta.arena_fence) * 16.0f;
            if (fp->position.x < lo)
                fp->position.x = lo;
            if (fp->position.x > hi)
                fp->position.x = hi;
        }
        if (meta.arena) {
            int32_t q;
            for (q = 0; q < sim->npc_count && q < TR_TICK_SIM_NPC_CAP; q++)
                if (sim->npcs[q].active && sim->npcs[q].catch_item > 0)
                    sim->npcs[q].active = 0;
        }
        slot = sim->world.my_player;
        if (slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP)
            sim->players[slot].is_controlled_by_film = 0;
        sim->world.ded_serv = sim->client.on ? 0 : 1;
        sim->world.net_mode = 0;
        sim->world.game_menu = 0;
        sim->world.my_player = 0;
        g_loop_t1 = wall_seconds();
        sim_s += g_loop_t1 - tick_t0;
        if (cfg.render_dir[0] && cfg.render_nticks > 0) {
            int ri;
            for (ri = 0; ri < cfg.render_nticks; ri++) {
                int32_t px;
                int32_t py;
                uint8_t *img;
                char name[64];
                if (cfg.render_ticks[ri] != tick_number)
                    continue;
                player_tile(sim, &px, &py);
                img = render_window(&ck.world, px - RENDER_W / 2,
                                    py - RENDER_H / 2,
                                    sim->world.world_surface);
                snprintf(name, sizeof(name), "tick%d-native.ppm",
                         (int)tick_number);
                if (!img || write_ppm(cfg.render_dir, name, img,
                                      RENDER_W / 2, RENDER_H / 2) != 0)
                    fprintf(stderr, "render tick %d failed\n",
                            (int)tick_number);
                free(img);
            }
        }

        if (cfg.dbg_fail_draw == (int32_t)tick_number)
            tr_rng_next(&sim->main_rand, 0x7fff); /* scratch: force a FAIL */

        draws = sim->main_rand.draw_count - draws_before;
        state = tr_rng_state_digest(&sim->main_rand);
        snprintf(state_hex, sizeof(state_hex), "%016" PRIx64, state);
        if (rec->tick != tick_number) {
            fprintf(stderr, "FAIL tick=%d record tick mismatch %d\n",
                    (int)tick_number, (int)rec->tick);
            goto fail;
        }
        if (cfg.probe) {
            /* no oracle records: nothing to compare */
        } else if ((int64_t)draws != rec->rand_draws && cfg.keep_going) {
            snprintf(note, sizeof(note), "rand_draws expected=%" PRId64 " actual=%" PRIu64,
                     rec->rand_draws, draws);
            fprintf(stderr, "MISMATCH tick=%d %s\n", (int)tick_number, note);
            if (slog)
                tr_tick_statelog_text(slog, tick_number, "mismatch", note);
            mismatches++;
        } else if ((int64_t)draws != rec->rand_draws) {
            uint64_t n;
            uint64_t i;
            uint64_t start;
            fprintf(stderr,
                    "FAIL tick=%d rand_draws expected=%" PRId64 " actual=%" PRIu64 "\n",
                    (int)tick_number, rec->rand_draws, draws);
            fprintf(stderr,
                    "debug call_count=%" PRIu64 " cap=%zu overflow=%d\n",
                    sim->main_rand.call_count, sim->main_rand.call_cap,
                    sim->main_rand.overflow);
            fflush(stderr);
            n = sim->main_rand.call_count;
            if (n > (uint64_t)TR_TICK_DRAW_CAP)
                n = (uint64_t)TR_TICK_DRAW_CAP;
            start = n > draws ? n - draws : 0;
            for (i = start; i < n; i++) {
                const tr_rng_call_t *c = &sim->main_draws[i];
                fprintf(stderr,
                        "main_draw i=%" PRIu64 " site=%u op=%u a0=%d a1=%d r=%d\n",
                        i, c->site, (unsigned)c->op, c->arg0, c->arg1,
                        c->result_i32);
            }
            if (cfg.draw_trace) {
                n = sim->gen_rand.call_count;
                if (n > (uint64_t)TR_TICK_DRAW_CAP)
                    n = (uint64_t)TR_TICK_DRAW_CAP;
                for (i = 0; i < n; i++) {
                    const tr_rng_call_t *c = &sim->gen_draws[i];
                    fprintf(stderr,
                            "gen_draw i=%" PRIu64 " site=%u op=%u a0=%d a1=%d r=%d\n",
                            i, c->site, (unsigned)c->op, c->arg0, c->arg1,
                            c->result_i32);
                }
            }
            goto fail;
        }
        if (!cfg.probe && strcmp(state_hex, rec->rand_state) != 0) {
            fprintf(stderr, "%s tick=%d rand_state expected=%s actual=%s\n",
                    cfg.keep_going ? "MISMATCH" : "FAIL",
                    (int)tick_number, rec->rand_state, state_hex);
            if (!cfg.keep_going)
                goto fail;
            if (slog) {
                snprintf(note, sizeof(note), "rand_state expected=%s actual=%s",
                         rec->rand_state, state_hex);
                tr_tick_statelog_text(slog, tick_number, "mismatch", note);
            }
            mismatches++;
        }
        if (rng_out)
            dump_rng_calls(rng_out, tick_number, sim->main_draws, sim->main_rand.call_count,
                           sim->main_rand.overflow);
        if (rng_gen_out)
            dump_rng_calls(rng_gen_out, tick_number, sim->gen_draws, sim->gen_rand.call_count,
                           sim->gen_rand.overflow);
        if (slog && tick_number >= cfg.statelog_from
            && statelog_tick(slog, sim, &ck, &arena, tick_number,
                             (int64_t)(sim->main_rand.draw_count - draws_origin)) != 0)
            goto fail;
        /* Digest ticks rehash dirty 64x64 chunks only. TileFrame/KillTile
         * mark their written tiles; clean catalog slots stay cached. */
        if (cfg.dump_dir[0] && cfg.dump_tick == tick_number
            && !(rec->digest[0]
                 && (meta.digest_every <= 0
                     || tick_number % meta.digest_every == 0
                     || tick_number == meta.ticks))) {
            rc = tr_tick_sim_store(sim, &ck);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d dump-store rc=%d %s\n",
                        (int)tick_number, rc, sim->err);
                goto fail;
            }
            err[0] = 0;
            if (col_hash_drain_cmp(stderr) != 0)
                goto fail;
            rc = tr_tick_checkpoint_recompute_root(&ck, &arena, err,
                                                   sizeof(err));
            if (rc != TR_CK_OK) {
                fprintf(stderr, "FAIL tick=%d dump-digest rc=%d %s\n",
                        (int)tick_number, rc, err);
                goto fail;
            }
            {
                char store[TR_TICK_TAPE_PATH];
                char saved_store[4096];
                if (join2(store, sizeof(store), cfg.dump_dir, "store") != 0
                    || (mkdir(cfg.dump_dir, 0755) != 0 && errno != EEXIST)
                    || write_dump_chunks(&ck, store) != 0) {
                    fprintf(stderr, "FAIL tick=%d dump chunks\n",
                            (int)tick_number);
                    goto fail;
                }
                memcpy(saved_store, ck.chunk_store, sizeof(saved_store));
                memcpy(ck.chunk_store, store, strlen(store) + 1);
                err[0] = 0;
                rc = tr_tick_checkpoint_write_mutated(&ck, cfg.dump_dir,
                                                      &arena, err,
                                                      sizeof(err));
                memcpy(ck.chunk_store, saved_store, sizeof(ck.chunk_store));
                if (rc != TR_CK_OK) {
                    fprintf(stderr, "FAIL tick=%d dump rc=%d %s\n",
                            (int)tick_number, rc, err);
                    goto fail;
                }
                fprintf(stderr, "dumped tick=%d dir=%s digest=%s\n",
                        (int)tick_number, cfg.dump_dir, ck.root_hex);
            }
        }
        if (cfg.digest_check > 1 && tick_number % cfg.digest_check == 0
            && !(rec->digest[0]
                 && (meta.digest_every <= 0 || tick_number % meta.digest_every == 0
                     || tick_number == meta.ticks))) {
            rc = tr_tick_sim_store(sim, &ck);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d digest_check store rc=%d %s\n",
                        (int)tick_number, rc, sim->err);
                goto fail;
            }
            rc = tr_tick_checkpoint_prepare_digest(&ck, &arena, err, sizeof(err));
            if (rc == TR_CK_OK)
                rc = tr_tick_checkpoint_digest_check(&ck, err, sizeof(err));
            if (rc != TR_CK_OK) {
                fprintf(stderr, "FAIL tick=%d digest_check %s\n", (int)tick_number, err);
                goto fail;
            }
        }
        if (rec->digest[0]
            && cfg.bench != 2
            && (cfg.bench ? tick_number == run_ticks
                          : (meta.digest_every <= 0
                             || tick_number % meta.digest_every == 0
                             || tick_number == meta.ticks))) {
            double digest_t0 = wall_seconds();
            tprof_begin(TPROF_STORE);
            rc = tr_tick_sim_store(sim, &ck);
            tprof_end(TPROF_STORE);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick=%d store rc=%d %s\n",
                        (int)tick_number, rc, sim->err);
                goto fail;
            }
            if (getenv("TICK_TAPE_TIMING"))
                fprintf(stderr, "TIMING digest_store %.3f\n",
                        wall_seconds() - digest_t0);
            if (cfg.ck_poison && tr_tick_sim_poison_residue(sim, &ck) > 0)
                fprintf(stderr, "ck_poison: the store at tick %d left sentinels\n",
                        (int)tick_number);
            err[0] = 0;
            if (aux_check(sim, tick_number, stderr) != 0)
                goto fail;
            tprof_begin(TPROF_DIGEST);
            if (cfg.dump_dir[0] && cfg.dump_tick == tick_number) {
                if (col_hash_drain_cmp(stderr) != 0)
                    goto fail;
                rc = tr_tick_checkpoint_recompute_root(&ck, &arena, err,
                                                       sizeof(err));
                tprof_end(TPROF_DIGEST);
                if (rc != TR_CK_OK) {
                    fprintf(stderr, "FAIL tick=%d digest rc=%d %s\n",
                            (int)tick_number, rc, err);
                    goto fail;
                }
            } else {
                rc = tr_tick_checkpoint_prepare_digest(&ck, &arena, err,
                                                       sizeof(err));
                if (rc != TR_CK_OK) {
                    tprof_end(TPROF_DIGEST);
                    fprintf(stderr, "FAIL tick=%d digest rc=%d %s\n",
                            (int)tick_number, rc, err);
                    goto fail;
                }
                if (getenv("TICK_TAPE_TIMING"))
                    fprintf(stderr, "TIMING digest_prepare %.3f\n",
                            wall_seconds() - digest_t0);
                if (cfg.digest_check > 0
                    && tr_tick_checkpoint_digest_check(&ck, err, sizeof(err)) != TR_CK_OK) {
                    tprof_end(TPROF_DIGEST);
                    fprintf(stderr, "FAIL tick=%d digest_check %s\n", (int)tick_number, err);
                    goto fail;
                }
                if (getenv("TICK_TAPE_TIMING"))
                    fprintf(stderr, "TIMING digest_check %.3f\n",
                            wall_seconds() - digest_t0);
                if (g_col_hash_fail || col_hash_submit(&ck, tick_number, rec->digest, stderr) != 0) {
                    tprof_end(TPROF_DIGEST);
                    fprintf(stderr, "FAIL tick=%d collections-hash submit\n",
                            (int)tick_number);
                    goto fail;
                }
                tprof_end(TPROF_DIGEST);
                if (getenv("TICK_TAPE_TIMING"))
                    fprintf(stderr, "TIMING digest_submit %.3f\n",
                            wall_seconds() - digest_t0);
                continue;
            }
            if (cfg.dump_dir[0] && cfg.dump_tick == tick_number) {
                char store[TR_TICK_TAPE_PATH];
                char saved_store[4096];
                if (join2(store, sizeof(store), cfg.dump_dir, "store") != 0) {
                    fprintf(stderr, "FAIL tick=%d dump store path\n",
                            (int)tick_number);
                    goto fail;
                }
                if (mkdir(cfg.dump_dir, 0755) != 0 && errno != EEXIST) {
                    fprintf(stderr, "FAIL tick=%d mkdir dump_dir\n",
                            (int)tick_number);
                    goto fail;
                }
                if (write_dump_chunks(&ck, store) != 0) {
                    fprintf(stderr, "FAIL tick=%d dump chunks\n",
                            (int)tick_number);
                    goto fail;
                }
                memcpy(saved_store, ck.chunk_store, sizeof(saved_store));
                memcpy(ck.chunk_store, store, strlen(store) + 1);
                err[0] = 0;
                rc = tr_tick_checkpoint_write_mutated(&ck, cfg.dump_dir,
                                                      &arena, err,
                                                      sizeof(err));
                memcpy(ck.chunk_store, saved_store, sizeof(ck.chunk_store));
                if (rc != TR_CK_OK) {
                    fprintf(stderr, "FAIL tick=%d dump rc=%d %s\n",
                            (int)tick_number, rc, err);
                    goto fail;
                }
                fprintf(stderr, "dumped tick=%d dir=%s digest=%s\n",
                        (int)tick_number, cfg.dump_dir, ck.root_hex);
            }
            if (strcmp(ck.root_hex, rec->digest) != 0) {
                /* Sized for the "/tick-%d" suffix snprintf appends to the
                 * up-to-TR_TICK_TAPE_PATH tape_dir (would otherwise warn
                 * with -Wformat-truncation and silently truncate). */
                char tick_dir[TR_TICK_TAPE_PATH + 32];
                int sec;
                static const char *sec_names[8] = {
                    "identity", "tiles", "world_globals", "generation_globals",
                    "structures", "collections", "work", "random"
                };
                fprintf(stderr,
                        "FAIL tick=%d digest expected=%s actual=%s\n",
                        (int)tick_number, rec->digest, ck.root_hex);
                for (sec = 0; sec < 8; sec++)
                    fprintf(stderr, "section %s %s\n", sec_names[sec],
                            ck.section_hex[sec]);
                snprintf(tick_dir, sizeof(tick_dir), "%s/tick-%d",
                         cfg.tape_dir, (int)tick_number);
                if (!dir_exists(tick_dir)
                    && tick_number == meta.ticks)
                    snprintf(tick_dir, sizeof(tick_dir), "%s/final",
                             cfg.tape_dir);
                if (dir_exists(tick_dir))
                    compare_oracle_checkpoint(tick_dir, &ck);
                if (cfg.keep_going) {
                    if (slog) {
                        snprintf(note, sizeof(note), "digest expected=%s actual=%s",
                                 rec->digest, ck.root_hex);
                        tr_tick_statelog_text(slog, tick_number, "mismatch", note);
                    }
                    mismatches++;
                    continue;
                }
                goto fail;
            }
        }
    }
    /* The run finished: no pass 2 is coming for a prefix. */
    g_loop_end_s = wall_seconds();
    if (getenv("TICK_TAPE_TIMING"))
        fprintf(stderr, "TIMING loop_total %.3f\n", g_loop_end_s - g_loop_t0);
    while (snap_n > 0) {
        snap_n--;
        kill(snap_pids[snap_n], SIGKILL);
        waitpid(snap_pids[snap_n], NULL, 0);
        snap_unlink_sock(snap_pids[snap_n]);
    }
    if (col_hash_drain_cmp(stderr) != 0)
        goto fail;
    if (rng_out && pclose(rng_out) != 0) {
        rng_out = NULL;
        fprintf(stderr, "FAIL rng_trace zstd\n");
        goto fail;
    }
    rng_out = NULL;
    if (rng_gen_out && pclose(rng_gen_out) != 0) {
        rng_gen_out = NULL;
        fprintf(stderr, "FAIL rng_trace_gen zstd\n");
        goto fail;
    }
    rng_gen_out = NULL;
    tr_light_log_close(sim);
    if (slog) {
        snprintf(note, sizeof(note), "\"ticks_run\": %d,\n  \"mismatches\": %d,\n"
                 "  \"load_ms\": %.3f,\n  \"store_ms\": %.3f,\n  \"prepare_ms\": %.3f",
                 (int)run_ticks, mismatches, load_s * 1000.0, g_slog_store_s * 1000.0,
                 g_slog_prepare_s * 1000.0);
        sim->par_for = NULL;
        if (tr_tick_statelog_close(slog, &ck, note) != 0) {
            slog = NULL;
            fprintf(stderr, "FAIL statelog close\n");
            goto fail;
        }
        slog = NULL;
    }
    if (mismatches > 0) {
        fprintf(stderr, "FAIL tape=%s mismatches=%d (keep_going)\n", cfg.tape_dir, mismatches);
        goto fail;
    }

    elapsed = wall_seconds() - t0;
    if (getenv("TICK_TAPE_TIMING"))
        fprintf(stderr, "TIMING close_total %.3f\n",
                wall_seconds() - g_loop_end_s);
    tprof_dump(stderr);
    if (cfg.budget_s > 0.0 && elapsed > cfg.budget_s) {
        fprintf(stderr,
                "FAIL tape=%s ticks=%d wall_s=%.4f ticks_per_second=%.1f budget_s=%.4f\n",
                cfg.tape_dir, (int)run_ticks, elapsed,
                elapsed > 0.0 ? (double)run_ticks / elapsed : 0.0, cfg.budget_s);
        tr_tick_checkpoint_release(&ck);
        tape_free_mem(mem);
        tape_free_sim(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_FAIL;
    }
    perf_ctl("disable\n");
    if (cfg.bench == 2) {
        if (insn_fd >= 0) {
            ioctl(insn_fd, PERF_EVENT_IOC_DISABLE, 0);
            insn = insn_counter_read(insn_fd);
            close(insn_fd);
        }
        if (cyc_fd >= 0) {
            ioctl(cyc_fd, PERF_EVENT_IOC_DISABLE, 0);
            cyc = insn_counter_read(cyc_fd);
            close(cyc_fd);
        }
        printf("BENCH-UNVERIFIED tape=%s ticks=%d sim_s=%.4f "
               "sim_ticks_per_second=%.1f us_per_tick=%.2f "
               "insn_per_tick=%lld cycles_per_tick=%lld\n",
               cfg.tape_dir, (int)run_ticks, sim_s,
               sim_s > 0.0 ? (double)run_ticks / sim_s : 0.0,
               1e6 * sim_s / (double)run_ticks,
               insn >= 0 ? insn / (long long)run_ticks : -1LL,
               cyc >= 0 ? cyc / (long long)run_ticks : -1LL);
        tr_tick_checkpoint_release(&ck);
        tape_free_mem(mem);
        tape_free_sim(sim);
        free(actions);
        free(meta.recs);
        return TR_TICK_TAPE_OK;
    }
    if (cfg.bench) {
        if (!meta.recs[run_ticks - 1].digest[0]) {
            fprintf(stderr, "FAIL bench last tick %d has no oracle digest\n",
                    (int)run_ticks);
            goto fail;
        }
        printf("BENCH tape=%s ticks=%d load_s=%.4f sim_s=%.4f "
               "sim_ticks_per_second=%.1f us_per_tick=%.2f wall_s=%.4f "
               "arena_mb=%.1f sim_mb=%.1f\n",
               cfg.tape_dir, (int)run_ticks, load_s, sim_s,
               sim_s > 0.0 ? (double)run_ticks / sim_s : 0.0,
               1e6 * sim_s / (double)run_ticks, elapsed,
               (double)arena.used / 1048576.0,
               (double)sizeof(*sim) / 1048576.0);
        worker_report(sim_s > 0.0 ? (double)run_ticks / sim_s : 0.0);
    }
    printf("PASS tape=%s ticks=%d wall_s=%.4f ticks_per_second=%.1f\n",
           cfg.tape_dir, (int)run_ticks, elapsed,
           elapsed > 0.0 ? (double)run_ticks / elapsed : 0.0);
    if (cfg.probe && probe_tileuse_t >= 0) {
        /* Port-only evidence: the clicked tile's final type and frames, so
         * tileuse arms that only shift frames (510/511) show their effect. */
        const tr_world_t *tw = &sim->ck->world;
        int32_t tx = probe_tileuse_x / 16;
        int32_t ty = probe_tileuse_y / 16;
        if (tx >= 0 && ty >= 0 && tx < tw->width && ty < tw->height
            && tr_worldgen_tile_in_array(tw, tx, ty)) {
            size_t tid = tr_tile_id(tw, tx, ty);
            printf("TILEUSE-FINAL tile %d,%d type=%u frameX=%d frameY=%d\n",
                   (int)tx, (int)ty, (unsigned)tw->tile_type[tid],
                   (int)tw->state[tid].frame_x,
                   (int)tw->state[tid].frame_y);
        }
        {
            /* Port-only evidence for the sign arm: the player's open sign
             * and the chat state the arm writes (Player.cs 26429-26458). */
            const tr_tick_player_t *smp = &sim->players[sim->world.my_player];
            printf("SIGN-FINAL player_sign=%d edit_sign=%d npc_chat_text=%d "
                   "corner=%d inventory=%d\n",
                   (int)smp->sign, (int)sim->world.edit_sign,
                   (int)sim->world.npc_chat_text,
                   (int)sim->world.npc_chat_corner_item,
                   (int)sim->world.player_inventory);
        }
    }
    if (run_ticks == meta.ticks)
        (void)aux_report(cfg.tape_dir);
    if (cfg.render_dir[0] && run_ticks == meta.ticks) {
        /* The oracle's final checkpoint, tiles only, over the window
         * around player 0 at the last tick. */
        int32_t px;
        int32_t py;
        int32_t x0;
        int32_t y0;
        uint8_t *mine;
        uint8_t *theirs = NULL;
        void *mem2 = malloc((size_t)1 << 30);
        tr_ck_arena_t arena2;
        tr_tick_checkpoint_t ck2;
        char fin[TR_TICK_TAPE_PATH];
        player_tile(sim, &px, &py);
        x0 = px - RENDER_W / 2;
        y0 = py - RENDER_H / 2;
        mine = render_window(&ck.world, x0, y0, sim->world.world_surface);
        tr_tick_checkpoint_init(&ck2);
        if (mem2 && join2(fin, sizeof(fin), cfg.tape_dir, "final") == 0) {
            tr_ck_arena_init(&arena2, mem2, (size_t)1 << 30);
            err[0] = 0;
            if (tr_tick_checkpoint_load_sections(
                    fin, &arena2, &ck2, TR_TICK_MASK_BIT(TR_TICK_SEC_TILES),
                    NULL, err, sizeof(err)) == TR_CK_OK)
                theirs = render_window(&ck2.world, x0, y0,
                                       sim->world.world_surface);
            else
                fprintf(stderr, "render: oracle final load failed %s\n", err);
        }
        if (mine)
            write_ppm(cfg.render_dir, "final-native.ppm", mine,
                      RENDER_W / 2, RENDER_H / 2);
        if (theirs)
            write_ppm(cfg.render_dir, "final-oracle.ppm", theirs,
                      RENDER_W / 2, RENDER_H / 2);
        printf("RENDER dir=%s window=%d,%d %dx%d identical=%d\n",
               cfg.render_dir, (int)x0, (int)y0, RENDER_W, RENDER_H,
               (mine && theirs
                && memcmp(mine, theirs, (size_t)RENDER_W * RENDER_H * 3) == 0)
                   ? 1 : 0);
        free(mine);
        free(theirs);
        tr_tick_checkpoint_release(&ck2);
        free(mem2);
    }
    tr_tick_checkpoint_release(&ck);
    tape_free_mem(mem);
    tape_free_sim(sim);
    free(actions);
    free(meta.recs);
    snap_resume_code(TR_TICK_TAPE_OK);
    return TR_TICK_TAPE_OK;

fail:
    if (snap_n > 0) {
        /* Hand pass 2 the newest frozen state (after tick snap_ticks[...]);
         * it resumes with tick_tape --resume. The children outlive this
         * process; an unresumed one dies at SNAP_TIMEOUT_S. */
        printf("AUX serve_snap tick=%d pid=%d\n",
               (int)snap_ticks[snap_n - 1], (int)snap_pids[snap_n - 1]);
        fflush(stdout);
    }
    if (rng_out)
        (void)pclose(rng_out);
    if (rng_gen_out)
        (void)pclose(rng_gen_out);
    if (slog) {
        snprintf(note, sizeof(note), "\"ticks_run\": %d,\n  \"mismatches\": %d,\n"
                 "  \"load_ms\": %.3f,\n  \"store_ms\": %.3f,\n  \"prepare_ms\": %.3f,\n"
                 "  \"failed\": true",
                 (int)t, mismatches, load_s * 1000.0, g_slog_store_s * 1000.0,
                 g_slog_prepare_s * 1000.0);
        if (sim)
            sim->par_for = NULL;
        (void)tr_tick_statelog_close(slog, &ck, note);
        slog = NULL;
    }
    {
        int ji;
        for (ji = 0; ji < COL_HASH_JOBS; ji++) {
            if (!g_col_jobs[ji].live)
                continue;
            close(g_col_jobs[ji].fd);
            (void)waitpid(g_col_jobs[ji].pid, NULL, 0);
            g_col_jobs[ji].live = 0;
        }
        g_col_njobs = 0;
    }
    worker_report(-1.0);
    elapsed = wall_seconds() - t0;
    fprintf(stderr, "tape_wall_s=%.4f\n", elapsed);
    tr_tick_checkpoint_release(&ck);
    tape_free_mem(mem);
    tape_free_sim(sim);
    free(actions);
    free(meta.recs);
    snap_resume_code(TR_TICK_TAPE_FAIL);
    return TR_TICK_TAPE_FAIL;
}

/* Fork server: verify the first run's input tile chunks once in the
 * parent; every child inherits the verified bytes (tick_checkpoint.c chunk
 * cache) instead of reading and hashing each chunk again. */
static void batch_warm_chunks(const char *first_line)
{
    char buf[16384];
    char conf[TR_TICK_TAPE_PATH];
    char json_path[TR_TICK_TAPE_PATH];
    char *p;
    char *text = NULL;
    size_t tn = 0;
    tape_meta meta;
    void *mem;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    char err[512];
    char *t;
    conf[0] = 0;
    snprintf(buf, sizeof(buf), "%s", first_line);
    for (p = strtok(buf, "\t\r\n"); p; p = strtok(NULL, "\t\r\n")) {
        if (strcmp(p, "--conf") == 0) {
            p = strtok(NULL, "\t\r\n");
            if (p)
                snprintf(conf, sizeof(conf), "%s", p);
            break;
        }
    }
    if (!conf[0] || read_all(conf, &text, &tn) != 0)
        return;
    t = strstr(text, "tape");
    if (!t || !(t = strchr(t, '='))) {
        free(text);
        return;
    }
    for (t++; *t == ' '; t++)
        ;
    t[strcspn(t, "\r\n")] = 0;
    if (join2(json_path, sizeof(json_path), t, "tape.json") != 0) {
        free(text);
        return;
    }
    free(text);
    memset(&meta, 0, sizeof(meta));
    if (parse_tape_json(json_path, &meta, stderr) != 0)
        return;
    free(meta.recs);
    mem = malloc((size_t)1 << 30);
    if (!mem)
        return;
    tr_ck_arena_init(&arena, mem, (size_t)1 << 30);
    tr_tick_checkpoint_init(&ck);
    tr_tick_checkpoint_chunk_cache(0, 1);
    if (tr_tick_checkpoint_load_sections(meta.input, &arena, &ck, TR_TICK_MASK_BIT(TR_TICK_SEC_TILES),
                                         NULL, err, sizeof(err)) == TR_CK_OK)
        tr_tick_checkpoint_release(&ck);
    else
        fprintf(stderr, "batch: chunk warm-up skipped: %s\n", err);
    tr_tick_checkpoint_chunk_cache(1, 0);
    free(mem);
}

int main(int argc, char **argv)
{
    FILE *list;
    static char line[16384];
    int worst = TR_TICK_TAPE_OK;
    long n = 0;
    int fd;
    size_t max_high = 0;
    size_t *shared_high;

    if (argc >= 2 && strcmp(argv[1], "--client") == 0) {
        argv[1] = argv[0];
        return client_main(argc - 1, argv + 1);
    }
    if (argc >= 3 && strcmp(argv[1], "--resume") == 0)
        return resume_main(argv[2], argc - 3, argv + 3);
    if (argc >= 2 && strcmp(argv[1], "--resume") == 0) {
        fprintf(stderr, "resume: needs SOCK\n");
        return 4;
    }
    if (argc >= 3 && strcmp(argv[1], "--serve") == 0) {
        g_serve_path = argv[2];
        /* The request children inherit it: server mode runs many at once,
         * so the state-log and splice encoders cap at 2 threads. */
        setenv("LUMINITE_BATCH", "1", 0);
        g_serve_log_fd = dup(1);
        g_serve_pre_fd = memfd_create("tick_tape_pre", 0);
        if (g_serve_pre_fd >= 0) {
            fflush(stdout);
            fflush(stderr);
            dup2(g_serve_pre_fd, 1);
            dup2(g_serve_pre_fd, 2);
        }
        argv[2] = argv[0];
        return tape_main(argc - 2, argv + 2);
    }
    /* --snapshot-layout: the sim layout signature a snapshot must match
     * (run-sweep keys its shared snapshot store by it). */
    if (argc == 2 && strcmp(argv[1], "--snapshot-layout") == 0) {
        char layout[160];
        snap_layout(layout, sizeof(layout));
        puts(layout);
        return 0;
    }
    if (argc != 3 || strcmp(argv[1], "--batch") != 0)
        return tape_main(argc, argv);
    /* The children inherit it (set in the parent, before any fork): a batch
     * runs many replays at once, so the state-log and splice encoders cap at
     * 2 threads each. */
    setenv("LUMINITE_BATCH", "1", 0);
    list = fopen(argv[2], "r");
    if (!list) {
        fprintf(stderr, "cannot open batch list %s\n", argv[2]);
        return TR_TICK_TAPE_CONFIG;
    }
    fd = memfd_create("tick_tape_arena", 0);
    if (fd < 0 || ftruncate(fd, (off_t)TR_TICK_TAPE_ARENA) != 0) {
        fprintf(stderr, "memfd arena failed\n");
        return TR_TICK_TAPE_FAIL;
    }
    shared_high = (size_t *)mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (shared_high == MAP_FAILED)
        shared_high = NULL;
    dup2(fileno(stdout), fileno(stderr));
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);
    /* Read the whole list first: a child's exit() would move the shared
     * file offset of a FILE the parent is still reading. */
    {
        static char *lines[100000];
        int nl = 0;
        int li;
        while (nl < 100000 && fgets(line, sizeof(line), list))
            lines[nl++] = strdup(line);
        fclose(list);
        list = NULL;
        if (nl > 0 && !getenv("TICK_CHUNK_CACHE_OFF"))
            batch_warm_chunks(lines[0]);
        for (li = 0; li < nl; li++) {
    {
        char *a[64];
        int ac = 0;
        char *p;
        snprintf(line, sizeof(line), "%s", lines[li]);
        p = line;
        char *tab;
        size_t len = strlen(line);
        int rc;
        int status = 0;
        pid_t pid;
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = 0;
        if (len == 0)
            continue;
        tab = strchr(p, '\t');
        if (!tab)
            continue;
        *tab = 0;
        a[ac++] = argv[0];
        {
            char *q = tab + 1;
            while (q && *q && ac < 63) {
                char *t2 = strchr(q, '\t');
                if (t2)
                    *t2 = 0;
                a[ac++] = q;
                q = t2 ? t2 + 1 : NULL;
            }
        }
        a[ac] = NULL;
        n++;
        printf("BATCH-BEGIN %ld\n", n);
        fflush(stdout);
        pid = fork();
        if (pid == 0) {
            void *arena;
            if (*p)
                setenv("GCOV_PREFIX", p, 1);
            else
                unsetenv("GCOV_PREFIX");
            arena = mmap(NULL, TR_TICK_TAPE_ARENA, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            if (arena == MAP_FAILED) {
                fprintf(stderr, "child arena map failed\n");
                exit(TR_TICK_TAPE_FAIL);
            }
#ifndef MADV_POPULATE_WRITE
#define MADV_POPULATE_WRITE 23 /* Linux 5.14 */
#endif
#ifndef FALLOC_FL_PUNCH_HOLE
#define FALLOC_FL_PUNCH_HOLE 0x02 /* glibc < 2.18 */
#define FALLOC_FL_KEEP_SIZE 0x01
#endif
#ifdef MADV_POPULATE_WRITE
            /* Map in one pass the pages earlier children used (they stay in
             * the memory file); the rest fault on first touch. */
            if (max_high > 0)
                (void)madvise(arena, (max_high + 4095) & ~(size_t)4095, MADV_POPULATE_WRITE);
#endif
            g_prealloc_arena = arena;
            rc = tape_main(ac, a);
            /* TICK_ARENA_TRACE=1: the run's arena high-water (the memfd
             * pages a run leaves resident; measurement aid). */
            if (getenv("TICK_ARENA_TRACE") && g_tape_arena_ref)
                fprintf(stderr, "ARENA used=%.1f MiB\n",
                        (double)g_tape_arena_ref->used / 1048576.0);
            fflush(stdout);
            fflush(stderr);
            memset(arena, 0, g_arena_high);
            if (shared_high)
                *shared_high = g_arena_high;
            exit(rc);
        }
        if (pid < 0) {
            fprintf(stderr, "fork failed\n");
            rc = TR_TICK_TAPE_FAIL;
        } else {
            (void)waitpid(pid, &status, 0);
            if (shared_high && *shared_high > max_high)
                max_high = *shared_high;
            if (WIFEXITED(status)) {
                rc = WEXITSTATUS(status);
            } else {
                /* The child died before re-zeroing: give the arena's pages
                 * back instead of memsetting the whole 3 GiB file (a memset
                 * faults every page resident and a crashed server then sits
                 * on the full arena; enough servers OOM the box). Punched
                 * holes read as zero, so the next child starts clean. */
                rc = TR_TICK_TAPE_FAIL;
                printf("child killed by signal %d\n", WIFSIGNALED(status) ? WTERMSIG(status) : -1);
                if (fallocate(fd, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE,
                              0, (off_t)TR_TICK_TAPE_ARENA) != 0)
                    perror("arena punch");
            }
        }
        printf("BATCH-END %d %ld\n", rc, n);
        fflush(stdout);
        if (rc != TR_TICK_TAPE_OK)
            worst = rc;
    }
        }
    }
    return worst;
}
