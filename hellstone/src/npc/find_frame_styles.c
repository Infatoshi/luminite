/* Remaining NPC.VanillaFindFrame arms for this lane.
 * Oracle: NPC.cs 50539-58430. Unreached inner branches stay fail-closed. */

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

int tr_npc_find_frame_is_town_like_type(int32_t type)
{
    /* VanillaFindFrame shared town/fighter case. NPC.cs 52064-52153. */
    switch (type) {
    case 17:
    case 18:
    case 19:
    case 20:
    case 21:
    case 22:
    case 26:
    case 27:
    case 28:
    case 31:
    case 37:
    case 38:
    case 44:
    case 54:
    case 73:
    case 77:
    case 78:
    case 79:
    case 80:
    case 104:
    case 107:
    case 108:
    case 120:
    case 124:
    case 140:
    case 142:
    case 159:
    case 160:
    case 162:
    case 167:
    case 178:
    case 181:
    case 185:
    case 196:
    case 197:
    case 198:
    case 201:
    case 202:
    case 203:
    case 207:
    case 208:
    case 209:
    case 212:
    case 213:
    case 227:
    case 228:
    case 229:
    case 287:
    case 294:
    case 295:
    case 296:
    case 310:
    case 311:
    case 312:
    case 313:
    case 314:
    case 322:
    case 323:
    case 324:
    case 326:
    case 338:
    case 339:
    case 340:
    case 353:
    case 368:
    case 369:
    case 441:
    case 453:
    case 460:
    case 462:
    case 463:
    case 489:
    case 534:
    case 550:
    case 588:
    case 630:
    case 632:
    case 633:
    case 635:
    case 637:
    case 638:
    case 656:
    case 663:
    case 670:
    case 678:
    case 679:
    case 680:
    case 681:
    case 682:
    case 683:
    case 684:
        return 1;
    default:
        return 0;
    }
}

static int is_like_town(const tr_tick_npc_t *npc)
{
    if (tr_npc_sets_acts_like_town_npc(npc->type))
        return 1;
    return npc->town_npc ? 1 : 0;
}

/* EmoteBubble.NewBubbleNPC / PickNPCEmote. EmoteBubble.cs 159-179, 334-969
 * (critters lane). Only the main-RNG draws and the emote list (whose length
 * picks the last draw) are simulated; the bubble itself (EmoteBubble.byID,
 * lifeTime, frames) only feeds drawing and is not part of the tick state. */
enum { EMOTE_CAP = 512 };
typedef struct {
    int32_t v[EMOTE_CAP];
    int32_t n;
} emote_list_t;

static void el_add(emote_list_t *l, int32_t e)
{
    if (l->n < EMOTE_CAP)
        l->v[l->n++] = e;
}

static int el_has(const emote_list_t *l, int32_t e)
{
    int32_t i;
    for (i = 0; i < l->n; i++)
        if (l->v[i] == e)
            return 1;
    return 0;
}

static void el_remove(emote_list_t *l, int32_t e)
{
    /* List<int>.Remove: the first occurrence. */
    int32_t i;
    for (i = 0; i < l->n; i++)
        if (l->v[i] == e) {
            for (; i + 1 < l->n; i++)
                l->v[i] = l->v[i + 1];
            l->n--;
            return;
        }
}

static int zbit(tr_tick_bits_byte_t z, int bit)
{
    return (z.value & (uint8_t)(1u << bit)) != 0;
}

static int emote_rng(tr_tick_sim_t *sim, int32_t max, uint32_t site)
{
    return tr_rng_next_max(&sim->main_rand, max, site);
}

static const tr_tick_player_t *emote_find_closest(tr_tick_sim_t *sim, float cx, float cy)
{
    /* Player.FindClosest(Center, 0, 0). Player.cs 3342-3363. */
    int32_t i, result = 0;
    float num = -1.0f;
    for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++)
        if (sim->players[i].active) {
            result = i;
            break;
        }
    for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *pl = &sim->players[i];
        float num2;
        if (!pl->active || pl->dead)
            continue;
        num2 = fabsf(pl->position.x + (float)(pl->width / 2) - (cx + 0.0f))
            + fabsf(pl->position.y + (float)(pl->height / 2) - (cy + 0.0f));
        if (num == -1.0f || num2 < num) {
            num = num2;
            result = i;
        }
    }
    return &sim->players[result];
}

static int zone_purity(const tr_tick_player_t *p)
{
    /* Player.InZonePurity. Player.TML.cs 453-460 (no mod biomes). */
    int one = zbit(p->zone3, 5) || zbit(p->zone1, 1) || zbit(p->zone1, 6) || zbit(p->zone2, 5)
        || zbit(p->zone1, 0) || zbit(p->zone4, 4);
    int two = zbit(p->zone2, 6) || zbit(p->zone4, 1) || zbit(p->zone4, 6) || zbit(p->zone1, 2)
        || zbit(p->zone4, 3) || zbit(p->zone1, 4);
    int three = zbit(p->zone4, 5) || zbit(p->zone4, 2) || zbit(p->zone1, 3) || zbit(p->zone1, 5)
        || zbit(p->zone3, 4);
    return !(one || two || three);
}

static void probe_town_npcs(tr_tick_sim_t *sim, emote_list_t *l, int32_t type)
{
    /* EmoteBubble.cs 471-488. */
    /* Per-call scratch: cleared or rewritten before every read (docs/mutable-statics.tsv). */
    static int32_t counts[688];
    int32_t j, k;
    memset(counts, 0, sizeof(counts));
    for (j = 0; j < 200 && j < sim->npc_count; j++)
        if (sim->npcs[j].active && sim->npcs[j].type >= 0 && sim->npcs[j].type < 688)
            counts[sim->npcs[j].type]++;
    for (k = 0; k < 688; k++)
        if (tr_npc_sets_face_emote(k) > 0 && counts[k] > 0 && k != type)
            el_add(l, tr_npc_sets_face_emote(k));
}

static void probe_emotions(tr_tick_sim_t *sim, emote_list_t *l)
{
    /* EmoteBubble.cs 546-569. */
    static const int32_t e[15] = { 0, 1, 2, 3, 15, 16, 17, 87, 91, 136, 134, 135, 137, 138, 139 };
    int32_t i;
    for (i = 0; i < 15; i++)
        el_add(l, e[i]);
    if (sim->world.blood_moon && !sim->world.day_time) {
        static const int32_t pick[3] = { 16, 1, 138 };
        int32_t item = pick[emote_rng(sim, 3, 563u)];
        el_add(l, item);
        el_add(l, item);
        el_add(l, item);
    }
}

static void probe_biomes(tr_tick_sim_t *sim, emote_list_t *l, const tr_tick_player_t *p)
{
    /* EmoteBubble.cs 490-514. */
    double ty = (double)(p->position.y / 16.0f);
    if (ty < sim->world.world_surface * 0.45)
        el_add(l, 22);
    else if (ty > sim->world.rock_layer + (double)(sim->world.max_tiles_y / 2) - 100.0)
        el_add(l, 31);
    else if (ty > sim->world.rock_layer)
        el_add(l, 30);
    else if (zbit(p->zone1, 2))
        el_add(l, 27);
    else if (zbit(p->zone1, 1))
        el_add(l, 26);
    else if (zbit(p->zone1, 6))
        el_add(l, 25);
    else if (zbit(p->zone1, 4))
        el_add(l, 24);
    else if (zbit(p->zone1, 5))
        el_add(l, 32);
    else if (ty < sim->world.world_surface
             && (p->position.x < 4000.0f
                 || p->position.x > (float)(16 * (sim->world.max_tiles_x - 250))))
        el_add(l, 29);
    else if (zbit(p->zone2, 5))
        el_add(l, 28);
    else if (zone_purity(p) && zbit(p->zone3, 1))
        el_add(l, 23);
}

static void probe_critters(tr_tick_sim_t *sim, emote_list_t *l, const tr_tick_npc_t *npc)
{
    /* EmoteBubble.cs 516-544. */
    float cy = npc->position.y + (float)(npc->height / 2);
    float num = 1.0f, num2 = 1.0f;
    if ((double)cy < sim->world.rock_layer * 16.0)
        num2 = 0.2f;
    else
        num = 0.2f;
    if ((float)tr_rng_next_double(&sim->main_rand, 526u) <= num) {
        if (sim->world.day_time) {
            static const int32_t e[7] = { 13, 12, 68, 62, 63, 69, 70 };
            int32_t i;
            for (i = 0; i < 7; i++)
                el_add(l, e[i]);
        }
        if (!sim->world.day_time
            || (sim->world.day_time && (sim->world.time < 5400.0 || sim->world.time > 48600.0)))
            el_add(l, 61);
        if (sim->world.npc_downed_goblins)
            el_add(l, 64);
        if (sim->world.npc_downed_frost)
            el_add(l, 66);
        if (sim->world.npc_downed_pirates)
            el_add(l, 65);
        if (sim->world.npc_downed_martians)
            el_add(l, 71);
        if (sim->world.world_gen_crimson)
            el_add(l, 67);
    }
    if ((float)tr_rng_next_double(&sim->main_rand, 540u) <= num2) {
        el_add(l, 72);
        el_add(l, 69);
    }
}

static void probe_items(emote_list_t *l, const tr_tick_player_t *p)
{
    /* EmoteBubble.cs 459-469. */
    el_add(l, 7);
    el_add(l, 73);
    el_add(l, 74);
    el_add(l, 75);
    el_add(l, 78);
    el_add(l, 90);
    if (p->stat_life < p->stat_life_max2 / 2)
        el_add(l, 84);
}

static void probe_bosses(tr_tick_sim_t *sim, emote_list_t *l)
{
    /* EmoteBubble.cs 571-702. */
    const tr_tick_world_t *w = &sim->world;
    int32_t num = 0, max_value = 10;
    if ((!w->npc_downed_boss1 && !w->day_time) || w->npc_downed_boss1)
        num = 1;
    if (w->npc_downed_boss2)
        num = 2;
    if (w->npc_downed_queen_bee || w->npc_downed_boss3)
        num = 3;
    if (w->hard_mode)
        num = 4;
    if (w->npc_downed_mech_boss_any)
        num = 5;
    if (w->npc_downed_plant_boss)
        num = 6;
    if (w->npc_downed_golem_boss)
        num = 7;
    if (w->npc_downed_ancient_cultist)
        num = 8;
    if (w->npc_downed_moonlord)
        max_value = 1;
#define BOSS_ROLL(cond_lo, lo) ((cond_lo) || (num >= (lo) && emote_rng(sim, max_value, 610u) == 0))
    if (BOSS_ROLL(num >= 1 && num <= 2, 1)) {
        el_add(l, 39);
        el_add(l, w->world_gen_crimson ? 41 : 40);
        el_add(l, 51);
    }
    if (BOSS_ROLL(num >= 2 && num <= 3, 2)) {
        el_add(l, 43);
        el_add(l, 42);
    }
    if (BOSS_ROLL(num >= 4 && num <= 5, 4)) {
        el_add(l, 44);
        el_add(l, 47);
        el_add(l, 45);
        el_add(l, 46);
    }
    if (BOSS_ROLL(num >= 5 && num <= 6, 5)) {
        if (!w->npc_downed_mech_boss1)
            el_add(l, 47);
        if (!w->npc_downed_mech_boss2)
            el_add(l, 45);
        if (!w->npc_downed_mech_boss3)
            el_add(l, 46);
        el_add(l, 48);
    }
    if (BOSS_ROLL(num == 6, 6)) {
        el_add(l, 48);
        el_add(l, 49);
        el_add(l, 50);
    }
    if (BOSS_ROLL(num == 7, 7)) {
        el_add(l, 49);
        el_add(l, 50);
        el_add(l, 52);
    }
    if (BOSS_ROLL(num == 8, 8)) {
        el_add(l, 52);
        el_add(l, 53);
    }
#undef BOSS_ROLL
    if (w->npc_downed_pirates && tr_npc_expert_mode(sim))
        el_add(l, 59);
    if (w->npc_downed_martians)
        el_add(l, 60);
    if (w->npc_downed_christmas_ice_queen)
        el_add(l, 57);
    if (w->npc_downed_christmas_santank)
        el_add(l, 58);
    if (w->npc_downed_christmas_tree)
        el_add(l, 56);
    if (w->npc_downed_halloween_king)
        el_add(l, 55);
    if (w->npc_downed_halloween_tree)
        el_add(l, 54);
    if (w->npc_downed_empress_of_light)
        el_add(l, 143);
    if (w->npc_downed_queen_slime)
        el_add(l, 144);
    if (w->npc_downed_deerclops)
        el_add(l, 150);
}

static void probe_debuffs(tr_tick_sim_t *sim, emote_list_t *l, const tr_tick_player_t *p,
                          const tr_tick_npc_t *npc)
{
    /* EmoteBubble.cs 446-457. */
    int32_t sel = p->selected_item;
    if (p->position.y + (float)(p->height / 2) > (float)(sim->world.max_tiles_y * 16 - 3200)
        || p->on_fire || npc->on_fire || p->on_fire2)
        el_add(l, 9);
    if (emote_rng(sim, 2, 451u) == 0)
        el_add(l, 11);
    if (p->poisoned || npc->poisoned || zbit(p->zone1, 4))
        el_add(l, 8);
    if ((sel >= 0 && sel < 59 && p->inventory[sel].type == 215) || emote_rng(sim, 3, 456u) == 0)
        el_add(l, 10);
}

static void probe_events(tr_tick_sim_t *sim, emote_list_t *l)
{
    /* EmoteBubble.cs 424-444. */
    const tr_tick_world_t *w = &sim->world;
    if ((w->birthday_party_genuine_party || w->birthday_party_manual_party)
        && emote_rng(sim, 3, 426u) == 0) {
        static const int32_t pick[4] = { 127, 128, 129, 126 };
        el_add(l, pick[emote_rng(sim, 4, 427u)]);
    }
    if (w->blood_moon || (!w->day_time && emote_rng(sim, 4, 429u) == 0))
        el_add(l, 18);
    if (w->eclipse || (w->hard_mode && emote_rng(sim, 4, 432u) == 0))
        el_add(l, 19);
    if ((!w->day_time || w->world_gen_spawn_meteor) && w->npc_downed_boss2)
        el_add(l, 99);
    if (w->pumpkin_moon
        || ((w->npc_downed_halloween_king || w->npc_downed_halloween_tree) && !w->day_time))
        el_add(l, 20);
    if (w->snow_moon
        || ((w->npc_downed_christmas_ice_queen || w->npc_downed_christmas_santank
             || w->npc_downed_christmas_tree)
            && !w->day_time))
        el_add(l, 21);
    if (w->dd2_event_ongoing || w->dd2_event_downed_invasion_t1 || w->dd2_event_downed_invasion_t2
        || w->dd2_event_downed_invasion_t3)
        el_add(l, 133);
}

static void probe_weather(tr_tick_sim_t *sim, emote_list_t *l, const tr_tick_player_t *p)
{
    /* EmoteBubble.cs 401-422. */
    if (sim->client.cloud_bg_active > 0.0f)
        el_add(l, 96);
    if (sim->world.cloud_alpha > 0.0f) {
        if (!sim->world.day_time)
            el_add(l, 5);
        el_add(l, 4);
        if (zbit(p->zone1, 5))
            el_add(l, 98);
        if (p->position.x < 4000.0f
            || (p->position.x > (float)(sim->world.max_tiles_x * 16 - 4000)
                && (double)p->position.y < sim->world.world_surface / 16.0))
            el_add(l, 97);
    } else {
        el_add(l, 95);
    }
    if (zbit(p->zone1, 2))
        el_add(l, 6);
}

static void probe_exceptions(tr_tick_sim_t *sim, emote_list_t *l, const tr_tick_npc_t *npc,
                             const tr_tick_npc_t *other)
{
    /* EmoteBubble.cs 704-967. */
    int32_t t = npc->type, ot = other ? other->type : -1;
#define ADD(...) do { static const int32_t a_[] = { __VA_ARGS__ }; size_t i_; \
        for (i_ = 0; i_ < sizeof(a_) / sizeof(a_[0]); i_++) el_add(l, a_[i_]); } while (0)
    if (t == 17) {
        ADD(80, 85, 85, 85, 85);
    } else if (t == 18) {
        ADD(73, 73, 84, 75);
    } else if (t == 19) {
        if (ot == 22)
            ADD(1, 1, 93, 92);
        else
            ADD(82, 82, 85, 85, 77, 93);
    } else if (t == 20) {
        if (el_has(l, 121))
            ADD(121, 121);
        ADD(14, 14);
    } else if (t == 22) {
        if (!sim->world.blood_moon) {
            if (ot == 19)
                ADD(1, 1, 93, 92);
            else
                ADD(79);
        }
        if (!sim->world.day_time)
            ADD(16, 16, 16);
    } else if (t == 37) {
        ADD(43, 43, 43, 72, 72);
    } else if (t == 38) {
        if (sim->world.blood_moon)
            ADD(77, 77, 77, 81);
        else
            ADD(77, 77, 81, 81, 81, 90, 90);
    } else if (t == 54) {
        if (sim->world.blood_moon) {
            ADD(43, 72, 1);
        } else {
            if (el_has(l, 111))
                ADD(111);
            ADD(17);
        }
    } else if (t == 107) {
        if (ot == 124) {
            el_remove(l, 111);
            ADD(0, 0, 0, 17, 17, 86, 88, 88);
        } else {
            if (el_has(l, 111))
                ADD(111, 111, 111);
            ADD(91, 92, 91, 92);
        }
    } else if (t == 108) {
        ADD(100, 89, 11);
    }
    if (t == 124) {
        if (ot == 107) {
            el_remove(l, 111);
            ADD(0, 0, 0, 17, 17, 88, 88);
            return;
        }
        if (el_has(l, 109))
            ADD(109, 109, 109);
        if (el_has(l, 108)) {
            el_remove(l, 108);
            if (sim->world.hard_mode)
                ADD(108, 108);
            else
                ADD(106, 106);
        }
        ADD(43, 2);
    } else if (t == 142) {
        ADD(32, 66, 17, 15, 15);
    } else if (t == 160) {
        ADD(10, 89, 94, 8);
    } else if (t == 178) {
        ADD(83, 83);
    } else if (t == 207) {
        ADD(28, 95, 93);
    } else if (t == 208) {
        ADD(94, 17, 3, 77);
    } else if (t == 209) {
        ADD(48, 83, 5, 5);
    } else if (t == 227) {
        ADD(63, 68);
    } else if (t == 228) {
        ADD(24, 24, 95, 8);
    } else if (t == 229) {
        ADD(93, 9, 65, 120, 59);
    } else if (t == 353) {
        if (el_has(l, 104))
            ADD(104, 104);
        if (el_has(l, 111))
            ADD(111, 111);
        ADD(67);
    } else if (t == 368) {
        ADD(85, 7, 79);
    } else if (t == 369) {
        if (!sim->world.blood_moon) {
            ADD(70, 70, 76, 76, 79, 79);
            if ((double)npc->position.y < sim->world.world_surface)
                ADD(29);
        }
    } else if (t == 453) {
        ADD(72, 69, 87, 3);
    } else if (t == 441) {
        ADD(100, 100, 1, 1, 1, 87);
    }
#undef ADD
}

static void new_bubble_npc(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, const tr_tick_npc_t *other)
{
    /* EmoteBubble.NewBubbleNPC + PickNPCEmote (netMode != 1). */
    /* Per-call scratch: cleared or rewritten before every read (docs/mutable-statics.tsv). */
    static emote_list_t l;
    const tr_tick_player_t *plr;
    int32_t i;
    int flag = 0;
    if (sim->world.net_mode == 1)
        return;
    plr = emote_find_closest(sim, npc->position.x + (float)(npc->width / 2),
                             npc->position.y + (float)(npc->height / 2));
    l.n = 0;
    for (i = 0; i < 200 && i < sim->npc_count; i++)
        if (sim->npcs[i].active && sim->npcs[i].boss)
            flag = 1;
    if (!flag) {
        if (emote_rng(sim, 3, 345u) == 0)
            probe_town_npcs(sim, &l, npc->type);
        if (emote_rng(sim, 3, 348u) == 0)
            probe_emotions(sim, &l);
        if (emote_rng(sim, 3, 351u) == 0)
            probe_biomes(sim, &l, plr);
        if (emote_rng(sim, 2, 354u) == 0)
            probe_critters(sim, &l, npc);
        if (emote_rng(sim, 2, 357u) == 0)
            probe_items(&l, plr);
        if (emote_rng(sim, 5, 360u) == 0)
            probe_bosses(sim, &l);
        if (emote_rng(sim, 2, 363u) == 0)
            probe_debuffs(sim, &l, plr, npc);
        if (emote_rng(sim, 2, 366u) == 0)
            probe_events(sim, &l);
        if (emote_rng(sim, 2, 369u) == 0)
            probe_weather(sim, &l, plr);
        probe_exceptions(sim, &l, npc, other);
    } else {
        /* ProbeCombat. EmoteBubble.cs 390-399. */
        static const int32_t c[7] = { 16, 1, 2, 91, 93, 84, 84 };
        for (i = 0; i < 7; i++)
            el_add(&l, c[i]);
    }
    /* NPCLoader.PickEmote is null without mods. */
    if (l.n > 0)
        (void)emote_rng(sim, l.n, 385u);
}

static int can_talk(const tr_tick_npc_t *npc)
{
    /* NPC.CanTalk. NPC.cs 773-778. */
    if (is_like_town(npc) && npc->ai_style == 7 && npc->velocity.y == 0.0f)
        return tr_npc_sets_is_town_pet(npc->type) ? 0 : 1;
    return 0;
}

static int town_talk_frames(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num,
                            int32_t num237)
{
    int32_t type = npc->type;
    int32_t num267;
    int32_t num17;
    int flag12;
    int32_t num268 = 0;
    int32_t num269 = 0;
    int32_t num270 = -1;
    int32_t num271 = -1;
    uint32_t u1;
    uint32_t u2;

    /* Talking frames. NPC.cs 52589-52643. EmoteBubble is unreached on a
     * 1-tick capture with frameCounter near 0 and stays fail-closed. */
    npc->frame_counter += 1.0;
    num267 = npc->frame.y / num;
    num17 = num237 - num267;
    u1 = (uint32_t)(num17 - 1);
    u2 = (uint32_t)(num17 - 4);
    if (u1 > 1u && u2 > 1u && num267 != 0) {
        npc->frame.y = 0;
        npc->frame_counter = 0.0;
    }
    flag12 = (npc->ai[0] == 3.0f) ? 1 : 0;
    if (npc->frame_counter < 10.0)
        num268 = 0;
    else if (npc->frame_counter < 16.0)
        num268 = num237 - 5;
    else if (npc->frame_counter < 46.0)
        num268 = num237 - 4;
    else if (npc->frame_counter < 60.0)
        num268 = num237 - 5;
    else if (npc->frame_counter < 216.0)
        num268 = 0;
    else if (npc->frame_counter == 216.0 && sim->world.net_mode != 1)
        num270 = 70; /* NPC.cs 52613 */
    else if (npc->frame_counter < 286.0)
        num268 = ((fmod(npc->frame_counter, 12.0) < 6.0) ? (num237 - 2) : 0);
    else if (npc->frame_counter < 320.0)
        num268 = 0;
    else if (npc->frame_counter == 320.0 && sim->world.net_mode != 1)
        num270 = 100; /* NPC.cs 52619-52622 */
    else
        num268 = ((npc->frame_counter < 420.0)
                  ? ((fmod(npc->frame_counter, 16.0) < 8.0) ? (num237 - 2) : 0)
                  : 0);

    if (npc->frame_counter < 70.0)
        num269 = 0;
    else if (npc->frame_counter == 70.0 && sim->world.net_mode != 1)
        num271 = 90; /* NPC.cs 52626-52629 */
    else if (npc->frame_counter < 160.0)
        num269 = ((fmod(npc->frame_counter, 16.0) < 8.0) ? (num237 - 2) : 0);
    else if (npc->frame_counter < 166.0)
        num269 = num237 - 5;
    else if (npc->frame_counter < 186.0)
        num269 = num237 - 4;
    else if (npc->frame_counter < 200.0)
        num269 = num237 - 5;
    else if (npc->frame_counter < 320.0)
        num269 = 0;
    else if (npc->frame_counter < 326.0)
        num269 = num237 - 1;
    else
        num269 = 0;

    (void)type;
    if (flag12) {
        /* NPC.cs 52631-52638: the chat partner Main.npc[(int)ai[2]]. */
        int32_t oi = (int32_t)npc->ai[2];
        const tr_tick_npc_t *other;
        if (oi < 0 || oi >= 200 || oi >= TR_TICK_SIM_NPC_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "talk partner index NPC.cs 52632");
        other = &sim->npcs[oi];
        if (num270 != -1)
            new_bubble_npc(sim, npc, other);
        if (num271 != -1 && can_talk(other))
            new_bubble_npc(sim, other, npc);
    }
    npc->frame.y = num * (flag12 ? num268 : num269);
    if (npc->frame_counter >= 420.0)
        npc->frame_counter = 0.0;
    return TR_TICK_OK;
}

static int town_talk_emote_frames(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                  int32_t num, int32_t num237)
{
    int32_t num272;
    int32_t num17;
    int flag13;
    int32_t num273 = 0;
    int32_t num274 = -1;
    int32_t num275, num276, num277, num278, num279, num280, num281;
    int32_t num282, num283, num284, num285;
    tr_tick_npc_t *partner;
    int32_t oi;

    /* Pair-talk frames. NPC.cs 52644-52792. */
    npc->frame_counter += 1.0;
    num272 = npc->frame.y / num;
    num17 = num237 - num272;
    if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u && num272 != 0) {
        npc->frame.y = 0;
        npc->frame_counter = 0.0;
    }
    flag13 = (npc->ai[0] == 16.0f) ? 1 : 0;
    if (npc->frame_counter < 10.0)
        num273 = 0;
    else if (npc->frame_counter < 16.0)
        num273 = num237 - 5;
    else if (npc->frame_counter < 22.0)
        num273 = num237 - 4;
    else if (npc->frame_counter < 28.0)
        num273 = num237 - 5;
    else if (npc->frame_counter < 34.0)
        num273 = num237 - 4;
    else if (npc->frame_counter < 40.0)
        num273 = num237 - 5;
    else if (npc->frame_counter == 40.0 && sim->world.net_mode != 1)
        num274 = 45; /* NPC.cs 52669 */
    else if (npc->frame_counter < 70.0)
        num273 = num237 - 4;
    else if (npc->frame_counter < 76.0)
        num273 = num237 - 5;
    else if (npc->frame_counter < 82.0)
        num273 = num237 - 4;
    else if (npc->frame_counter < 88.0)
        num273 = num237 - 5;
    else if (npc->frame_counter < 94.0)
        num273 = num237 - 4;
    else if (npc->frame_counter < 100.0)
        num273 = num237 - 5;
    else if (npc->frame_counter == 100.0 && sim->world.net_mode != 1)
        num274 = 45; /* NPC.cs 52683 */
    else if (npc->frame_counter < 130.0)
        num273 = num237 - 4;
    else if (npc->frame_counter < 136.0)
        num273 = num237 - 5;
    else if (npc->frame_counter < 142.0)
        num273 = num237 - 4;
    else if (npc->frame_counter < 148.0)
        num273 = num237 - 5;
    else if (npc->frame_counter < 154.0)
        num273 = num237 - 4;
    else if (npc->frame_counter < 160.0)
        num273 = num237 - 5;
    else if (npc->frame_counter != 160.0 || sim->world.net_mode == 1)
        num273 = ((npc->frame_counter < 220.0)
                  ? (num237 - 4)
                  : ((npc->frame_counter < 226.0) ? (num237 - 5) : 0));
    else
        num274 = 75; /* NPC.cs 52699 */

    if (flag13 && num274 != -1) {
        /* Emote pair pick. NPC.cs 52701-52788. */
        oi = (int32_t)npc->ai[2];
        if (oi < 0 || oi >= 200 || oi >= TR_TICK_SIM_NPC_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "emote partner index NPC.cs 52704");
        partner = &sim->npcs[oi];
        num275 = (int32_t)npc->local_ai[2];
        num276 = (int32_t)npc->local_ai[3];
        num277 = (int32_t)partner->local_ai[3]; /* NPC.cs 52704 */
        num278 = (int32_t)partner->local_ai[2]; /* NPC.cs 52705 */
        num279 = 3 - num275 - num276;
        num280 = 0;
        if (npc->frame_counter == 40.0)
            num280 = 1;
        if (npc->frame_counter == 100.0)
            num280 = 2;
        if (npc->frame_counter == 160.0)
            num280 = 3;
        num281 = 3 - num280;
        num282 = -1;
        num283 = 0;
        while (num282 < 0) {
            num17 = num283 + 1;
            num283 = num17;
            if (num17 >= 100)
                break;
            num282 = emote_rng(sim, 2, 52726u);
            if (num282 == 0 && num278 >= num276)
                num282 = -1;
            if (num282 == 1 && num277 >= num275)
                num282 = -1;
            if (num282 == -1 && num281 <= num279)
                num282 = 2;
        }
        if (num282 == 0) {
            partner->local_ai[3] += 1.0f; /* NPC.cs 52738 */
            num277++;
        }
        if (num282 == 1) {
            partner->local_ai[2] += 1.0f; /* NPC.cs 52743 */
            num278++;
        }
        /* Utils.SelectRandom<int>(Main.rand, 38, 37, 36). Utils.cs 1441. */
        {
            static const int32_t pick[3] = { 38, 37, 36 };
            num284 = pick[emote_rng(sim, 3, 52747u)];
        }
        num285 = num284;
        switch (num282) {
            case 0:
                switch (num284) {
                    case 38:
                        num285 = 37;
                        break;
                    case 37:
                        num285 = 36;
                        break;
                    case 36:
                        num285 = 38;
                        break;
                }
                break;
            case 1:
                switch (num284) {
                    case 38:
                        num285 = 36;
                        break;
                    case 37:
                        num285 = 38;
                        break;
                    case 36:
                        num285 = 37;
                        break;
                }
                break;
        }
        if (num281 == 0) {
            if (num277 >= 2)
                num284 -= 3;
            if (num278 >= 2)
                num285 -= 3;
        }
        /* EmoteBubble.NewBubble x2 (NPC.cs 52786-52787) is presentation:
         * EmoteBubble.cs 132-156 draws no RNG. */
    }
    npc->frame.y = num * num273; /* NPC.cs 52790: both ternary arms are num273. */
    if (npc->frame_counter >= 420.0)
        npc->frame_counter = 0.0;
    return TR_TICK_OK;
}

static int town_walk_frames(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num,
                            int32_t num236)
{
    int32_t type = npc->type;
    int32_t num287 = 6;
    int32_t num288;
    int32_t count;

    /* Walk frame counter. NPC.cs 52819-52868. */
    if (type == 632)
        num287 = 12;
    if (type == 534)
        num287 = 12;
    if (type == 638)
        num287 = 12;
    if (type == 656)
        num287 = 12;
    if (tr_npc_sets_is_town_slime(type))
        num287 = 12;
    if (type == 489) {
        num287 = 8;
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
        npc->frame_counter += 0.5;
    } else {
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
        npc->frame_counter += 1.0;
    }
    if (type == 462)
        num287 = 9;
    num288 = num * 2;
    if (type == 638)
        num288 = num * 9;
    if (type == 656)
        num288 = num;
    if (tr_npc_sets_is_town_slime(type))
        num288 = num;
    if (npc->frame.y < num288)
        npc->frame.y = num288;
    if (npc->frame_counter > (double)num287) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame town walk type NPC.cs 52867");
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y / num >= count - num236)
        npc->frame.y = num288;
    return TR_TICK_OK;
}

static int town_shooting_frame(int32_t type, float circle_y)
{
    /* NPC.GetShootingFrame. NPC.cs 50352-50376. Town-attack Guide/Arms Dealer. */
    int32_t n = -4;
    if (circle_y < -0.3f)
        n = 1;
    if (circle_y < -0.1f)
        n = 0;
    if (circle_y > 0.1f)
        n = 2;
    if (circle_y > 0.3f)
        n = 3;
    if (type == 228 || type == 229 || type == 209 || type == 22 || type == 368) {
        if (n == -4)
            n = 1;
        if (circle_y >= -0.1f)
            n++;
    }
    return n;
}

int tr_npc_find_frame_town_like(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type;
    int32_t num236;
    int32_t num237;
    int32_t count;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "town-like FindFrame");
    type = npc->type;
    if (!tr_npc_find_frame_is_town_like_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame town type NPC.cs 52073");
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame town type NPC.cs 52073");
    /* Client TownNPCProfiles texture arm is `false && !dedServ`. NPC.cs 52156. */
    num236 = is_like_town(npc) ? tr_npc_sets_extra_frames_count(type) : 0;
    if (npc->velocity.y == 0.0f) {
        if (npc->direction == 1)
            npc->sprite_direction = 1;
        if (npc->direction == -1)
            npc->sprite_direction = -1;
        /* NPC.cs 52172-52173. Town slimes face the other way. */
        if (tr_npc_sets_is_town_slime(type))
            npc->sprite_direction *= -1;
        count = sim->world.npc_frame_count[type];
        num237 = count - tr_npc_sets_attack_frame_count(type);
        if (npc->ai[0] == 23.0f) {
            /* NPC.cs 52176-52190. */
            int32_t num238, num17, num239;

            npc->frame_counter += 1.0;
            num238 = npc->frame.y / num;
            num17 = num237 - num238;
            if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u && num238 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            num239 = !(npc->frame_counter < 6.0) ? num237 - 4 : num237 - 5;
            if (npc->ai[1] < 6.0f)
                num239 = num237 - 5;
            npc->frame.y = num * num239;
            return TR_TICK_OK;
        }
        if (npc->ai[0] >= 20.0f && npc->ai[0] <= 22.0f) {
            /* Town slimes and pets sitting / resting. NPC.cs 52191-52352. */
            int32_t n = npc->frame.y / num;
            int flag11 = tr_npc_sets_is_town_slime(type);
            int sel = (int32_t)npc->ai[0];
            float a1 = npc->ai[1];
#define TOWN_PET_STEP(lo, hi, cap_hi, cap_to, wrap, thr, gt)                          \
            do {                                                                      \
                if (a1 > 30.0f && (n < (lo) || n > (hi)))                             \
                    n = (lo);                                                         \
                if (n > 0)                                                            \
                    npc->frame_counter += 1.0;                                        \
                if (gt ? npc->frame_counter > (thr) : npc->frame_counter >= (thr)) {  \
                    npc->frame_counter = 0.0;                                         \
                    n++;                                                              \
                    if (n > (cap_hi) && a1 > 30.0f)                                   \
                        n = (cap_to);                                                 \
                    if (n > (wrap))                                                   \
                        n = 0;                                                        \
                }                                                                     \
            } while (0)
            if (sel == 20) {
                if (flag11)
                    TOWN_PET_STEP(8, 13, 13, 8, 13, 12.0, 0);
                if (type == 656)
                    TOWN_PET_STEP(7, 9, 8, 8, 9, 4.0, 1);
                if (type == 637)
                    TOWN_PET_STEP(10, 16, 13, 13, 16, 4.0, 1);
                if (type == 638)
                    TOWN_PET_STEP(23, 27, 26, 24, 27, 4.0, 1);
            } else if (sel == 21) {
                if (type == 656)
                    TOWN_PET_STEP(10, 16, 13, 13, 16, 4.0, 1);
                if (type == 637)
                    TOWN_PET_STEP(17, 21, 19, 19, 21, 4.0, 1);
                if (type == 638)
                    TOWN_PET_STEP(17, 22, 21, 18, 22, 4.0, 1);
            } else {
                if (type == 656) {
                    int32_t num241 = sim->world.npc_frame_count[type];

                    if (npc->ai[1] > 40.0f && (n < 17 || n >= num241))
                        n = 17;
                    if (n > 0)
                        npc->frame_counter += 1.0;
                    if (npc->frame_counter > 4.0) {
                        npc->frame_counter = 0.0;
                        n++;
                        if (n > 20 && npc->ai[1] > 40.0f)
                            n = 19;
                        if (n >= num241)
                            n = 0;
                    }
                }
                if (type == 637) {
                    if (a1 > 30.0f && (n < 17 || n > 27))
                        n = 17;
                    if (n > 0)
                        npc->frame_counter += 1.0;
                    if (npc->frame_counter > 4.0) {
                        npc->frame_counter = 0.0;
                        n++;
                        if (n > 27)
                            n = !(a1 <= 30.0f) ? 22 : 20;
                        else if (a1 <= 30.0f && n == 22)
                            n = 0;
                        else if (a1 > 30.0f && n > 19 && n < 22)
                            n = 22;
                    }
                }
            }
#undef TOWN_PET_STEP
            npc->frame.y = n * num;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 2.0f) {
            /* NPC.cs 52354-52368. */
            npc->frame_counter += 1.0;
            if (npc->frame.y / num == num237 - 1 && npc->frame_counter >= 5.0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else if (npc->frame.y / num == 0 && npc->frame_counter >= 40.0) {
                npc->frame.y = num * (num237 - 1);
                npc->frame_counter = 0.0;
            } else if (npc->frame.y != 0 && npc->frame.y != num * (num237 - 1)) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 11.0f) {
            /* Pirate anim. NPC.cs 52369-52404. The emote bubble is
             * presentation; the dust 216 and gore 580-582 are state.
             * NPC.VanillaFindFrame ai[0] 11 dust arm NPC.cs 52370-52390 */
            int32_t fy = npc->frame.y / num;
            npc->frame_counter += 1.0;
            if (fy == num237 - 1 && npc->frame_counter >= 50.0) {
                if (npc->frame_counter == 50.0) {
                    /* Entity.Center: position + (width / 2, height / 2), int halves. */
                    float cx = npc->position.x + (float)(npc->width / 2);
                    float cy = npc->position.y + (float)(npc->height / 2);
                    float dx = (float)(-npc->direction) * 8.0f;
                    int32_t num242 = tr_rng_next_max(&sim->main_rand, 4, 52373u);
                    int32_t m;
                    int rc;
                    for (m = 0; m < 3 + num242; m++) {
                        int32_t ds = -1;
                        float vx, vy;
                        float px = cx + dx - 5.0f + 0.0f;
                        float py = cy + 0.0f - 5.0f + 8.0f;
                        rc = tr_npc_dust_new(sim, px, py, 3, 6, 216, (float)(-npc->direction), 1.0f,
                                             0, 0, 0, 0, 0, 1.0f, &ds);
                        if (rc != TR_TICK_OK)
                            return rc;
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                        if (rc != TR_TICK_OK)
                            return rc;
                        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 0.5f, vy * 0.5f);
                        if (rc != TR_TICK_OK)
                            return rc;
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                    if (tr_rng_next_max(&sim->main_rand, 30, 52381u) == 0) {
                        int32_t gs = 600;
                        float gvx, gvy;
                        int32_t gt = tr_rng_next_range(&sim->main_rand, 580, 583, 52382u);
                        rc = tr_npc_gore_new_slot(sim, cx + dx, cy + 0.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
                        if (rc != TR_TICK_OK)
                            return rc;
                        rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
                        if (rc != TR_TICK_OK)
                            return rc;
                        gvx *= 0.5f;
                        gvy *= 0.5f;
                        gvy = fabsf(gvy);
                        gvx = -fabsf(gvx) * (float)npc->direction;
                        rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                if (npc->frame_counter >= 100.0
                    && tr_rng_next_max(&sim->main_rand, 20, 52390u) == 0) {
                    npc->frame.y = 0;
                    npc->frame_counter = 0.0;
                }
            } else if (fy == 0 && npc->frame_counter >= 20.0) {
                npc->frame.y = num * (num237 - 1);
                npc->frame_counter = 0.0;
            } else if (npc->frame.y != 0
                       && npc->frame.y != num * (num237 - 1)) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 5.0f) {
            /* Sitting. NPC.cs 52405-52410. */
            npc->frame.y = num * (num237 - 3);
            if (type == 637)
                npc->frame.y = num * 19;
            npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 6.0f) {
            /* Party player frames. NPC.cs 52412-52439. Dust is presentation. */
            int32_t num245 = npc->frame.y / num;
            int32_t num17 = num237 - num245;
            int32_t num246;
            npc->frame_counter += 1.0;
            if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u
                && num245 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (npc->frame_counter < 10.0)
                num246 = 0;
            else if (npc->frame_counter < 16.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 46.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 60.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 66.0)
                num246 = 0;
            else if (npc->frame_counter < 72.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 102.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 108.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 114.0)
                num246 = 0;
            else if (npc->frame_counter < 120.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 150.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 156.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 162.0)
                num246 = 0;
            else if (npc->frame_counter < 168.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 198.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 204.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 210.0)
                num246 = 0;
            else if (npc->frame_counter < 216.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 246.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 252.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 258.0)
                num246 = 0;
            else if (npc->frame_counter < 264.0)
                num246 = num237 - 5;
            else if (npc->frame_counter < 294.0)
                num246 = num237 - 4;
            else if (npc->frame_counter < 300.0)
                num246 = num237 - 5;
            else
                num246 = 0;
            npc->frame.y = num * num246;
            if (npc->frame_counter >= 300.0)
                npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        if ((npc->ai[0] == 7.0f || npc->ai[0] == 19.0f)
            && !tr_npc_sets_is_town_pet(type)) {
            /* Look-at-player. NPC.cs 52441-52467. */
            int32_t num249 = npc->frame.y / num;
            int32_t num17 = num237 - num249;
            int32_t num250 = 0;
            npc->frame_counter += 1.0;
            if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u
                && num249 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (npc->frame_counter < 16.0)
                num250 = 0;
            else if (npc->frame_counter == 16.0)
                new_bubble_npc(sim, npc, NULL); /* NPC.cs 52454 */
            else if (npc->frame_counter < 128.0)
                num250 = (fmod(npc->frame_counter, 16.0) < 8.0)
                    ? (num237 - 2) : 0;
            else if (npc->frame_counter < 160.0)
                num250 = 0;
            else if (npc->frame_counter != 160.0)
                num250 = (npc->frame_counter < 220.0)
                    ? ((fmod(npc->frame_counter, 12.0) < 6.0)
                       ? (num237 - 2) : 0)
                    : 0;
            else
                new_bubble_npc(sim, npc, NULL); /* NPC.cs 52462 */
            npc->frame.y = num * num250;
            if (npc->frame_counter >= 220.0)
                npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 9.0f) {
            /* PlotTileLine interact. NPC.cs 52468-52486. */
            int32_t num251 = npc->frame.y / num;
            int32_t num17 = num237 - num251;
            int32_t num252;
            npc->frame_counter += 1.0;
            if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u
                && num251 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (npc->frame_counter < 10.0)
                num252 = 0;
            else if (npc->frame_counter < 16.0)
                num252 = num237 - 5;
            else
                num252 = num237 - 4;
            if (npc->ai[1] < 16.0f)
                num252 = num237 - 5;
            if (npc->ai[1] < 10.0f)
                num252 = 0;
            npc->frame.y = num * num252;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 18.0f) {
            /* Tavernkeep player. NPC.cs 52487-52512. */
            int32_t num253 = npc->frame.y / num;
            int32_t num17 = num237 - num253;
            int32_t num254 = 0;
            npc->frame_counter += 1.0;
            if ((uint32_t)(num17 - 1) > 1u && (uint32_t)(num17 - 4) > 1u
                && num253 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (npc->frame_counter < 10.0)
                num254 = 0;
            else if (npc->frame_counter < 16.0)
                num254 = num237 - 1;
            else
                num254 = num237 - 2;
            if (npc->ai[1] < 16.0f)
                num254 = num237 - 1;
            if (npc->ai[1] < 10.0f)
                num254 = 0;
            num254 = count - 2;
            npc->frame.y = num * num254;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 10.0f || npc->ai[0] == 13.0f) {
            /* Thrown / nurse heal frames. NPC.cs 52513-52532. */
            int32_t num255;
            int32_t num17;
            int32_t num256 = 10;
            int32_t num257 = 6;
            int32_t num258;
            npc->frame_counter += 1.0;
            num255 = npc->frame.y / num;
            num17 = num255 - num237;
            if ((uint32_t)num17 > 3u && num255 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            if (type == 633) {
                num256 = 0;
                num257 = 2;
            }
            if (npc->frame_counter < (double)num256)
                num258 = 0;
            else if (npc->frame_counter < (double)(num256 + num257))
                num258 = num237;
            else if (npc->frame_counter < (double)(num256 + num257 * 2))
                num258 = num237 + 1;
            else if (npc->frame_counter < (double)(num256 + num257 * 3))
                num258 = num237 + 2;
            else if (npc->frame_counter < (double)(num256 + num257 * 4))
                num258 = num237 + 3;
            else
                num258 = 0;
            npc->frame.y = num * num258;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 15.0f) {
            /* Melee swing frames. NPC.cs 52533-52545. */
            int32_t num259;
            int32_t num17;
            float num260;
            int32_t num261;
            int32_t atk = tr_npc_sets_attack_time(type);
            npc->frame_counter += 1.0;
            num259 = npc->frame.y / num;
            num17 = num259 - num237;
            if ((uint32_t)num17 > 3u && num259 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            num260 = (atk == 0) ? 0.0f : (npc->ai[1] / (float)atk);
            if (num260 > 0.65f)
                num261 = num237;
            else if (num260 > 0.5f)
                num261 = num237 + 1;
            else if (num260 > 0.35f)
                num261 = num237 + 2;
            else if (num260 > 0.0f)
                num261 = num237 + 3;
            else
                num261 = 0;
            npc->frame.y = num * num261;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 25.0f) {
            /* Shimmer state. NPC.cs 52547-52549. */
            npc->frame.y = num;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 12.0f) {
            /* Shooting frames. NPC.cs 52550-52560. Town-attack Guide/Arms Dealer. */
            int32_t num262;
            int32_t num17;
            int32_t num263;
            npc->frame_counter += 1.0;
            num262 = npc->frame.y / num;
            num17 = num262 - num237;
            if ((uint32_t)num17 > 4u && num262 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            num263 = num237 + town_shooting_frame(type, npc->ai[2]);
            npc->frame.y = num * num263;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 14.0f || npc->ai[0] == 24.0f) {
            /* Magic aura frames. NPC.cs 52562-52583. EmoteBubble is presentation. */
            int32_t num264;
            int32_t num17;
            int32_t num265 = 12;
            int32_t num266;
            npc->frame_counter += 1.0;
            num264 = npc->frame.y / num;
            num17 = num264 - num237;
            if ((uint32_t)num17 > 1u && num264 != 0) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            num266 = (fmod(npc->frame_counter, (double)num265) * 2.0
                      < (double)num265) ? num237 : (num237 + 1);
            npc->frame.y = num * num266;
            if (npc->ai[0] == 24.0f && npc->frame_counter >= 240.0)
                npc->frame.y = 0;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 1001.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame town ai[0]=1001 NPC.cs 52585");
        if (can_talk(npc) && (npc->ai[0] == 3.0f || npc->ai[0] == 4.0f))
            return town_talk_frames(sim, npc, num, num237);
        if (can_talk(npc) && (npc->ai[0] == 16.0f || npc->ai[0] == 17.0f))
            return town_talk_emote_frames(sim, npc, num, num237);
        if (npc->velocity.x == 0.0f) {
            /* Idle. NPC.cs 52794-52817. */
            if (type == 638) {
                /* Town dog idle loop. NPC.cs 52795-52807. */
                int32_t n286 = npc->frame.y / num;
                if (n286 > 7)
                    n286 = 0;
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 4.0) {
                    npc->frame_counter = 0.0;
                    n286++;
                    if (n286 > 7)
                        n286 = 0;
                }
                npc->frame.y = n286 * num;
                return TR_TICK_OK;
            }
            if (type == 140 || type == 489) {
                npc->frame.y = num;
                npc->frame_counter = 0.0;
            } else {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            }
            return TR_TICK_OK;
        }
        return town_walk_frames(sim, npc, num, num236);
    }

    /* Airborne. NPC.cs 52874-52928. */
    if (type == 462) {
        /* Fritz mid-air. NPC.cs 52874-52881. */
        npc->frame_counter = 0.0;
        npc->frame.y = npc->velocity.y < 0.0f ? num : num * 2;
        return TR_TICK_OK;
    }
    if (tr_npc_sets_is_town_slime(type)) {
        /* Slime hop frames. NPC.cs 52884-52919. */
        int32_t num289 = npc->frame.y / num;
        npc->sprite_direction = -npc->direction;
        if (npc->velocity.y < 0.0f) {
            if (num289 < 2 || num289 > 3) {
                num289 = 2;
                npc->frame_counter = -1.0;
            }
            if ((npc->frame_counter += 1.0) >= 4.0) {
                npc->frame_counter = 0.0;
                num289++;
                if (num289 >= 3)
                    num289 = 3;
            }
            npc->frame.y = num289 * num;
        } else if (npc->velocity.y > 0.0f) {
            if (num289 < 3 || num289 > 6) {
                num289 = 3;
                npc->frame_counter = -1.0;
            }
            if ((npc->frame_counter += 1.0) >= 4.0) {
                npc->frame_counter = 0.0;
                num289++;
                if (num289 >= 6)
                    num289 = 6;
            }
            npc->frame.y = num289 * num;
        }
    } else {
        npc->frame_counter = 0.0;
        npc->frame.y = num;
    }
    if (type == 489 || type == 21 || type == 31 || type == 294 || type == 326
        || type == 295 || type == 296 || type == 44 || type == 77 || type == 120
        || type == 140 || type == 159 || type == 167 || type == 197
        || type == 201 || type == 202)
        npc->frame.y = 0;
    if (type == 638)
        npc->frame.y = num * 8;
    return TR_TICK_OK;
}

int tr_npc_find_frame_owl(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type;
    int32_t count;
    int32_t num57;
    int32_t num58;
    int32_t num59;
    int32_t num60;
    int32_t fc;

    /* Owl. NPC.cs 55957-56006. */
    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "owl FindFrame");
    type = npc->type;
    npc->sprite_direction = -npc->direction;
    npc->rotation = npc->velocity.x * 0.1f;
    if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
        num57 = npc->frame.y / num;
        if (num57 < 0 || num57 >= 8)
            npc->frame.y = 0;
        fc = tr_f64_to_i32(npc->frame_counter);
        if (fc % 40 != 0
            || tr_rng_next_max(&sim->main_rand, 80, 55965u) == 0)
            npc->frame_counter += 1.0;
        {
            double fc1 = npc->frame_counter + 1.0;
            double rem = fc1 - 40.0 * (double)tr_f64_to_i32(fc1 / 40.0);
            if (rem == 39.0)
                npc->frame_counter = (double)(40 * tr_rng_next_max(&sim->main_rand,
                                                                   3, 55969u));
        }
        fc = tr_f64_to_i32(npc->frame_counter);
        num58 = (fc % 40) / 10;
        num59 = fc / 40;
        num60 = 0;
        switch (num59) {
        case 0:
            if (num58 == 3)
                num58 = 1;
            num60 = num58;
            break;
        case 1:
            if (num58 == 3)
                num58 = 1;
            num60 = 0;
            if (num58 != 0)
                num60 = 2 + num58;
            break;
        case 2:
            num60 = 0;
            if (num58 != 0)
                num60 = 4 + num58;
            break;
        default:
            break;
        }
        npc->frame.y = num * num60;
        return TR_TICK_OK;
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 5.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame owl type NPC.cs 56003");
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y >= num * count || npc->frame.y < num * 8)
        npc->frame.y = num * 8;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style2_extra(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type;
    int32_t count;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "style-2 extra FindFrame");
    type = npc->type;
    if (type == 133) {
        /* NPC.cs 56268-56288. */
        if (npc->velocity.x > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x);
        }
        if (npc->velocity.x < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x)
                + 3.14f;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 8.0)
            npc->frame.y = num;
        else
            npc->frame.y = 0;
        if (npc->frame_counter >= 16.0) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
        }
        if ((double)npc->life < (double)npc->life_max * 0.5)
            npc->frame.y += num * 2;
        return TR_TICK_OK;
    }
    if (type == 116) {
        /* NPC.cs 56289-56305. */
        if (npc->velocity.x > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x);
        }
        if (npc->velocity.x < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x)
                + 3.14f;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 5.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (type < 0 || type >= 688)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56303");
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
        return TR_TICK_OK;
    }
    if (type == 170 || type == 171 || type == 180) {
        /* NPC.cs 55750-55761. */
        npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * 14)
            npc->frame.y = 0;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-2 type NPC.cs 56208");
}

int tr_npc_find_frame_style16_extra(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type;
    int32_t count;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "style-16 extra FindFrame");
    type = npc->type;
    if (type != 615)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-16 type NPC.cs 56348");
    /* NPC.cs 56380-56391. */
    npc->sprite_direction = npc->direction;
    if (!npc->wet && npc->ai[2] == 1.0f) {
        npc->frame.y = 4 * num;
        return TR_TICK_OK;
    }
    if (!npc->wet)
        npc->frame_counter += 1.0;
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 56348");
    count = sim->world.npc_frame_count[type];
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= (double)(7 * (count - 1)))
        npc->frame_counter = 0.0;
    npc->frame.y = tr_f64_to_i32(npc->frame_counter / 7.0) * num;
    return TR_TICK_OK;
}

static int32_t frame_count_of(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 688)
        return 0;
    return sim->world.npc_frame_count[type];
}

static void face_on_ground(tr_tick_npc_t *npc)
{
    if (npc->direction == 1)
        npc->sprite_direction = 1;
    if (npc->direction == -1)
        npc->sprite_direction = -1;
}

int tr_npc_find_frame_critter_supported(int32_t type)
{
    switch (type) {
    case 46: case 303: case 337: case 443: case 540: case 614:
    case 646: case 647: case 648: case 649: case 650: case 651: case 652:
    case 299: case 538: case 539:
    case 639: case 640: case 641: case 642: case 643: case 644: case 645:
    case 148: case 149:
    case 300: case 447: case 610:
    case 361: case 445: case 687:
        return 1;
    default:
        return 0;
    }
}

int tr_npc_find_frame_critter(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type = npc->type;
    int32_t count = frame_count_of(sim, type);

    switch (type) {
    case 46: case 303: case 337: case 443: case 540: case 614:
    case 646: case 647: case 648: case 649: case 650: case 651: case 652:
        /* Bunny family. NPC.cs 58329-58375. */
        if (npc->velocity.y == 0.0f) {
            face_on_ground(npc);
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
                return TR_TICK_OK;
            }
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= count)
                npc->frame.y = 0;
        } else if (npc->velocity.y < 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 4;
        } else if (npc->velocity.y > 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 6;
        }
        return TR_TICK_OK;
    case 299: case 538: case 539:
    case 639: case 640: case 641: case 642: case 643: case 644: case 645:
        /* Squirrel family. NPC.cs 58012-58053. */
        if (npc->velocity.y == 0.0f) {
            face_on_ground(npc);
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
                return TR_TICK_OK;
            }
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 0.5f);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 6.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= count - 1)
                npc->frame.y = num;
        } else if (npc->velocity.y < 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 2;
        } else if (npc->velocity.y > 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 4;
        }
        return TR_TICK_OK;
    case 148: case 149: case 168: case 470: {
        /* Penguins. NPC.cs 57954-58011. */
        int32_t num50 = 0;
        if (npc->local_ai[0] == 2.0f) num50 = 3;
        if (npc->local_ai[0] == 3.0f) num50 = 6;
        if (npc->local_ai[0] == 4.0f) num50 = 9;
        num50 *= num;
        if (npc->velocity.y == 0.0f) {
            face_on_ground(npc);
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = num50;
                npc->frame_counter = 0.0;
                return TR_TICK_OK;
            }
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
            if (npc->frame_counter < 6.0) {
                npc->frame.y = num50;
                return TR_TICK_OK;
            }
            if (npc->frame_counter < 12.0) {
                npc->frame.y = num + num50;
                return TR_TICK_OK;
            }
            if (npc->frame_counter < 15.0) {
                npc->frame.y = num * 2 + num50;
                return TR_TICK_OK;
            }
            npc->frame_counter = 0.0;
            npc->frame.y = num * 2 + num50;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 2 + num50;
        }
        return TR_TICK_OK;
    }
    case 300: case 447: case 610:
        /* Mouse and rat. NPC.cs 58054-58140 (identical arms). */
        if (npc->velocity.y == 0.0f) {
            face_on_ground(npc);
            if (npc->velocity.x == 0.0f) {
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 8.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                }
                if (npc->frame.y / num > 1)
                    npc->frame.y = 0;
                return TR_TICK_OK;
            }
        }
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 0.5f);
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num >= count)
            npc->frame.y = num * 2;
        return TR_TICK_OK;
    case 361: case 445: case 687:
        /* Frogs. NPC.cs 58141-58195. */
        npc->sprite_direction = npc->direction;
        if (npc->wet) {
            npc->frame_counter = 0.0;
            if (npc->velocity.x > 0.25f || npc->velocity.x < -0.25f)
                npc->frame.y = num * 10;
            else if (npc->velocity.x > 0.15f || npc->velocity.x < -0.15f)
                npc->frame.y = num * 11;
            else
                npc->frame.y = num * 12;
        } else if (npc->velocity.y == 0.0f) {
            if (npc->velocity.x == 0.0f) {
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 6.0) {
                    npc->frame_counter = 0.0;
                    npc->frame.y += num;
                }
                if (npc->frame.y > num * 5)
                    npc->frame.y = 0;
                return TR_TICK_OK;
            }
            npc->frame_counter += 1.0;
            if (npc->frame_counter < 6.0) {
                npc->frame.y = 0;
                return TR_TICK_OK;
            }
            if (npc->frame_counter < 12.0) {
                npc->frame.y = num * 6;
                return TR_TICK_OK;
            }
            if (npc->frame_counter < 18.0) {
                npc->frame.y = num * 8;
                return TR_TICK_OK;
            }
            npc->frame.y = num * 9;
            if (npc->frame_counter >= 23.0)
                npc->frame_counter = 0.0;
        } else if (npc->velocity.y > 0.0f) {
            npc->frame.y = num * 9;
        } else {
            npc->frame.y = num * 8;
        }
        return TR_TICK_OK;
    case 230: case 593:
        /* Goldfish walkers. NPC.cs 57559-57590. */
        if (npc->velocity.y == 0.0f) {
            npc->rotation = 0.0f;
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
                return TR_TICK_OK;
            }
            npc->frame_counter += (double)(fabsf(npc->velocity.x) * 2.0f);
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 10.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y / num >= sim->world.npc_frame_count[type])
                npc->frame.y = 0;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
            if (npc->velocity.y > 4.0f)
                npc->rotation -= npc->velocity.y * 0.01f;
        }
        return TR_TICK_OK;
    case 362: case 364: case 608: case 602:
        /* Ducks, grebe and seagull on the ground. NPC.cs 56007-56025, 56065-56081. */
        npc->sprite_direction = npc->direction;
        if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
            return TR_TICK_OK;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * 10)
            npc->frame.y = num * 3;
        if (npc->frame.y < num * 3)
            npc->frame.y = num * 3;
        return TR_TICK_OK;
    case 616: case 617: {
        /* Turtles. NPC.cs 58196-58235. */
        double n185 = npc->velocity.x == 0.0f ? 10.0 : 5.0;
        npc->sprite_direction = npc->direction;
        if (npc->wet) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > n185) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y > num * 13)
                    npc->frame.y = num * 8;
            }
            return TR_TICK_OK;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 8.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y > num * 7)
                npc->frame.y = 0;
        }
        if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        }
        if (npc->velocity.y != 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 8;
        }
        return TR_TICK_OK;
    }
    case 625: {
        /* Sea turtle. NPC.cs 58236-58275. */
        double n175 = npc->velocity.x == 0.0f ? 8.0 : 4.0;
        npc->sprite_direction = npc->direction;
        if (npc->wet) {
            if (npc->frame.y < num * 6)
                npc->frame.y = num * 6;
            npc->frame_counter += 1.0;
            if (npc->frame_counter > n175) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y > num * 11)
                    npc->frame.y = num * 6;
            }
            return TR_TICK_OK;
        }
        if (npc->frame.y > num * 5)
            npc->frame.y = 0;
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 7.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y > num * 5)
                npc->frame.y = 0;
        }
        if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            npc->frame.y = 0;
        }
        return TR_TICK_OK;
    }
    case 366: case 367:
        /* Scorpions. NPC.cs 58306-58325. */
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        if (npc->velocity.x == 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        npc->frame_counter += (double)(fabsf(npc->velocity.x) * 1.0f);
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
        return TR_TICK_OK;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented critter FindFrame type=%d NPC.cs 50557",
                                (int)type);
    }
}
