/* Exact port of NPC.VanillaAI_Inner aiStyle 0 (bound NPCs).
 * Oracle: NPC.cs 12960-13047 dispatch, AI_000_TransformBoundNPC 33097-33104,
 * Transform 65472-65546. Census types 105, 106, 123, 354, 376, 579, 589.
 * Wet 376/579 movement stays fail-closed until a wet fixture. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tile_query.h"

#include <string.h>

static const int32_t k_style0_types[] = {
    105, 106, 123, 354, 376, 579, 589,
    /* No bound-NPC arm: TargetClosest and the plain slow-down. NPC.cs 12960-13047. */
    76, 146, 403, 404, 408, 664
};

static const char *const k_goblin_names[] = {
    "Grodax", "Sarx", "Xon", "Mrunok", "Nuxatk", "Tgerd", "Darz", "Smador",
    "Stazen", "Mobart", "Knogs", "Tkanus", "Negurk", "Nort", "Durnok",
    "Trogem", "Stezom", "Gnudar", "Ragz", "Fahd", "Xanos", "Arback", "Fjell",
    "Dalek", "Knub"
};

static const char *const k_wizard_names[] = {
    "Dalamar", "Dulais", "Elric", "Arddun", "Maelor", "Leomund", "Hirael",
    "Gwentor", "Greum", "Gearroid", "Fizban", "Ningauble", "Seonag", "Sargon",
    "Merlyn", "Magius", "Berwyn", "Arwyn", "Alasdair", "Tagar", "Abram",
    "Xanadu"
};

static const char *const k_mechanic_names[] = {
    "Shayna", "Korrie", "Ginger", "Brooke", "Jenny", "Autumn", "Nancy", "Ella",
    "Kayla", "Selah", "Sophia", "Marshanna", "Lauren", "Trisha", "Shirlena",
    "Sheena", "Ellen", "Amy", "Dawn", "Susana", "Meredith", "Selene", "Terra",
    "Sally"
};

int tr_npc_style0_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style0_types) / sizeof(k_style0_types[0]); i++) {
        if (k_style0_types[i] == type)
            return 1;
    }
    return 0;
}

static int32_t player_talk_npc(const tr_tick_sim_t *sim, int32_t i)
{
    /* Player.talkNPC is schema-skipped (compiler-generated backing field).
     * GetUninitializedObject restore leaves the int at 0. tick_accept may
     * override sim->player_talk_npc[i] from talk_npc. */
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    return sim->player_talk_npc[i];
}

static int32_t bound_free_type(int32_t type)
{
    /* NPC.cs 12964-12983. */
    if (type == 589) return 588;
    if (type == 105) return 107;
    if (type == 106) return 108;
    if (type == 123) return 124;
    if (type == 354) return 353;
    if (type == 376) return 369;
    if (type == 579) return 550;
    return -1;
}

static int names_for_type(int32_t type, const char *const **names, int32_t *count)
{
    if (type == 107) {
        *names = k_goblin_names;
        *count = (int32_t)(sizeof(k_goblin_names) / sizeof(k_goblin_names[0]));
        return 1;
    }
    if (type == 108) {
        *names = k_wizard_names;
        *count = (int32_t)(sizeof(k_wizard_names) / sizeof(k_wizard_names[0]));
        return 1;
    }
    if (type == 124) {
        *names = k_mechanic_names;
        *count = (int32_t)(sizeof(k_mechanic_names) / sizeof(k_mechanic_names[0]));
        return 1;
    }
    return 0;
}

static int give_town_unique_data(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type)
{
    const char *const *names;
    int32_t count;
    int32_t idx;
    const char *name;
    size_t nlen;

    /* GiveTownUniqueDataToNPCsThatNeedIt. NPC.cs 65308-65323. */
    if (!(npc->town_npc || (type >= 0 && tr_npc_sets_spawns_with_custom_name(type))
          || (type >= 0 && tr_npc_sets_acts_like_town_npc(type))))
        return TR_TICK_OK;
    if (!names_for_type(type, &names, &count)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GiveTownUniqueData type=%d NPC.cs 65313",
                                (int)type);
    }
    /* getNewNPCName. NPC.cs 1466-1478. Then GetNameForVariant calls it again
     * (LegacyNPCProfile.cs 70). StackedNPCProfile.RollVariation is 0. */
    idx = tr_rng_next_max(&sim->gen_rand, count, 1477u);
    (void)idx;
    idx = tr_rng_next_max(&sim->gen_rand, count, 1477u);
    if (idx < 0 || idx >= count) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GiveTownUniqueData name index NPC.cs 1477");
    }
    name = names[idx];
    nlen = strlen(name);
    if (nlen > 2147483647u)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GiveTownUniqueData name length NPC.cs 1477");
    if (tr_tick_sim_intern(sim, name, (int32_t)nlen, &npc->given_name) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GiveTownUniqueData intern NPC.cs 65313");
    npc->town_npc_variation_index = 0;
    if (type >= 0 && type < 688 && sim->world.npc_shimmered_town_npcs[type])
        npc->town_npc_variation_index = 1;
    npc->needs_unique_info_update = 1;
    return TR_TICK_OK;
}

static int npc_transform(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t new_type)
{
    int32_t extra;
    int value_zero;
    int32_t buff_type[20];
    int32_t buff_time[20];
    uint8_t player_interaction[256];
    float shimmer;
    int32_t old_height;
    int32_t old_type;
    int32_t life;
    int32_t life_max;
    tr_tick_vec2_t velocity;
    float px;
    float py;
    int32_t sprite_direction;
    uint8_t spawned_from_statue;
    int32_t who;
    int32_t old_direction_y;
    float gfx_off_y;
    float vanilla_gravity;
    float vanilla_max_fall_speed;
    int rc;
    int i;

    /* Transform. NPC.cs 65472-65546. No-op on clients. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    extra = npc->extra_value;
    value_zero = (npc->value == 0.0f) ? 1 : 0;
    memcpy(buff_type, npc->buff_type, sizeof(buff_type));
    memcpy(buff_time, npc->buff_time, sizeof(buff_time));
    memcpy(player_interaction, npc->player_interaction, sizeof(player_interaction));
    shimmer = npc->shimmer_transparency;
    old_height = npc->height;
    old_type = npc->type;
    life = npc->life;
    life_max = npc->life_max;
    velocity = npc->velocity;
    px = npc->position.x;
    py = npc->position.y + (float)old_height;
    sprite_direction = npc->sprite_direction;
    spawned_from_statue = npc->spawned_from_statue;
    who = npc->who_am_i;
    old_direction_y = npc->old_direction_y;
    gfx_off_y = npc->gfx_off_y;
    vanilla_gravity = npc->vanilla_gravity;
    vanilla_max_fall_speed = npc->vanilla_max_fall_speed;

    rc = tr_npc_set_defaults_keep_place(sim, npc, new_type);
    if (rc != TR_TICK_OK)
        return rc;
    memcpy(npc->player_interaction, player_interaction, sizeof(player_interaction));
    npc->spawned_from_statue = spawned_from_statue;
    npc->sprite_direction = sprite_direction;
    npc->who_am_i = who;
    npc->old_direction_y = old_direction_y;
    npc->gfx_off_y = gfx_off_y;
    npc->vanilla_gravity = vanilla_gravity;
    npc->vanilla_max_fall_speed = vanilla_max_fall_speed;
    npc->position.x = px;
    npc->position.y = py;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    npc->velocity = velocity;
    npc->position.y -= (float)npc->height;
    for (i = 0; i < 20; i++) {
        npc->buff_type[i] = buff_type[i];
        npc->buff_time[i] = buff_time[i];
    }
    if (value_zero)
        npc->value = 0.0f;
    if (npc->life_max == life_max)
        npc->life = life;
    npc->shimmer_transparency = shimmer;

    switch (new_type) {
    case 107:
    case 108:
    case 124:
    case 353:
    case 369:
    case 550:
    case 588:
    case 679:
    case 680:
    case 683:
    case 684:
        /* UpdateHomeTileState. NPC.cs 39928-39937. NetMessage is netMode 2. */
        npc->homeless = 1;
        npc->home_tile_x = tr_f32_to_i32(npc->position.x
                                         + (float)(npc->width / 2)) / 16;
        npc->home_tile_y = tr_f32_to_i32(npc->position.y
                                         + (float)npc->height) / 16;
        break;
    default:
        break;
    }

    npc->extra_value = extra;

    /* TransformVisuals. NPC.cs 65385-65447. Bound-to-town pairs have no
     * dust/gore; netOffset add/sub is a no-op when the offset is zero. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!((old_type == 158 && new_type == 159)
          || (old_type == 159 && new_type == 158)
          || (old_type == 478 && new_type == 479)
          || (old_type == 406 && new_type == 405)
          || (old_type == 428 && new_type == 427)
          || (old_type == 427 && new_type == 426)
          || (old_type == new_type))) {
        /* No RNG or gore on this pair. */
    } else if (old_type != new_type) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented TransformVisuals %d->%d NPC.cs 65385",
                                (int)old_type, (int)new_type);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;

    rc = give_town_unique_data(sim, npc, npc->type);
    if (rc != TR_TICK_OK)
        return rc;
    if (npc->town_npc) {
        npc->homeless = 1;
        /* WorldGen.CheckAchievement_RealEstateAndTownSlimes is presentation. */
    }
    npc->alt_texture = 0;
    if (sim->world.net_mode == 2)
        npc->net_update = 1;
    return TR_TICK_OK;
}

static int transform_bound(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t player_id,
                           int32_t npc_type)
{
    int rc;

    /* AI_000_TransformBoundNPC. NPC.cs 33097-33104.
     * SetTalkNPC writes schema-skipped talkNPC. */
    rc = npc_transform(sim, npc, npc_type);
    if (rc != TR_TICK_OK)
        return rc;
    /* BestiaryTracker.Chats.RegisterChatStartWith(this), and again from
     * SetTalkNPC (Player.cs 3047); the set makes the second a no-op. */
    rc = tr_bestiary_register_chat(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    if (player_id >= 0 && player_id < TR_TICK_SIM_PLAYER_CAP)
        sim->player_talk_npc[player_id] = npc->who_am_i;
    (void)player_id;
    return TR_TICK_OK;
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->liquid || !w->tile_type) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

/* WorldGen.SolidTile WorldGen.cs 51917; out of range is caught as false. */
static int solid_tile(const tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t b;
    int32_t t;
    if (!w || x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    b = w->state[tr_tile_id(w, x, y)].bits;
    if (!(b & TR_STATE_ACTIVE))
        return 0;
    t = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    return t < 699 && sim->world.tile_solid[t] && !sim->world.tile_solid_top[t]
        && (b & TR_STATE_HALF_BLOCK) == 0 && (b & TR_STATE_SLOPE_MASK) == 0
        && (b & TR_STATE_ACTUATED) == 0;
}

static void damp_velocity_x(tr_tick_npc_t *npc, float mul, double eps)
{
    npc->velocity.x *= mul;
    if ((double)npc->velocity.x > -eps && (double)npc->velocity.x < eps)
        npc->velocity.x = 0.0f;
}

int tr_npc_ai_style_000(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t i;
    int32_t n;
    int rc;
    int32_t free_type;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_000 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_000 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style0_supported_type(type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=0 NPC.cs 12960",
                                (int)type);
    }

    /* NPC.cs 12961-12986. */
    if (sim->world.net_mode != 1) {
        n = sim->player_count;
        if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
        for (i = 0; i < n && i < 255; i++) {
            tr_tick_player_t *pl = &sim->players[i];
            if (!pl->active)
                continue;
            if (player_talk_npc(sim, i) != npc->who_am_i)
                continue;
            free_type = bound_free_type(npc->type);
            if (free_type < 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED bound type=%d NPC.cs 12964",
                                        (int)npc->type);
            }
            rc = transform_bound(sim, npc, i, free_type);
            if (rc != TR_TICK_OK)
                return rc;
            type = npc->type;
        }
    }

    /* NPC.cs 12988-12991. After Transform, type is the freed town NPC. */
    if (type != 376 && type != 579) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = npc->direction;
    }

    if (type == 376 || type == 579) {
        int32_t tx;
        int32_t ty;
        uint8_t liq;

        tx = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f);
        ty = tr_f32_to_i32(npc->position.y - 4.0f) / 16;
        liq = tile_liquid(&sim->ck->world, tx, ty);
        if (npc->wet || liq > 0) {
            /* Float and drift toward land. NPC.cs 12994-13034. */
            const tr_world_t *w = &sim->ck->world;
            float cx = npc->position.x + (float)(npc->width / 2);
            float cy = npc->position.y + (float)(npc->height / 2);
            int32_t dir = (cx / 16.0f > (float)(sim->world.max_tiles_x / 2)) ? -1 : 1;
            int32_t num2 = 12;
            int32_t num3 = tr_f32_to_i32(cx) / 16;
            int32_t j = tr_f32_to_i32(cy) / 16;
            int32_t k;
            int flag = 0;
            npc->velocity.y = -0.4f;
            if (dir > 0) {
                for (k = num3; k < num3 + num2; k++)
                    if (solid_tile(sim, w, k, j))
                        flag = 1;
            } else {
                for (k = num3; k > num3 - num2; k--)
                    if (solid_tile(sim, w, k, j))
                        flag = 1;
            }
            if (type == 579)
                flag = 1;
            if (flag) {
                npc->velocity.x *= 0.99f;
                if ((double)npc->velocity.x > -0.01 && (double)npc->velocity.x < 0.01)
                    npc->velocity.x = 0.0f;
                return TR_TICK_OK;
            }
            npc->velocity.x += (float)dir * 0.01f;
            if (npc->velocity.x > 0.2f)
                npc->velocity.x *= 0.95f;
            if (npc->velocity.x < -0.2f)
                npc->velocity.x *= 0.95f;
            return TR_TICK_OK;
        }
        damp_velocity_x(npc, 0.93f, 0.1);
    } else {
        /* NPC.cs 13041-13044. */
        damp_velocity_x(npc, 0.93f, 0.1);
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style0(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* VanillaFindFrame: Sleeping Angler 376 and bound Golfer 589. Frame
     * height: NPC.cs 50535-50547 (1 under dedServ). */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style0_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-0 type NPC.cs 50557");
    }
    if (npc->type == 664) {
        /* The bat-style case for 664. NPC.cs 56747-56789. */
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * sim->world.npc_frame_count[664])
            npc->frame.y = 0;
    }
    if (npc->type == 376) {
        /* Sleeping Angler. NPC.cs 53962-53969. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 30.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y >= num * 2)
                npc->frame.y = 0;
        }
    }
    if (npc->type == 589) {
        /* Bound Golfer. NPC.cs 53971-54036 (critters lane). */
        int32_t num72 = npc->frame.y / num;
        npc->frame_counter += 1.0;
        if (npc->velocity.y != 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
        }
        if (num72 >= 12) {
            if (npc->frame_counter > 6.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y >= num * tr_npc_sets_main_npc_frame_count(npc->type))
                    npc->frame.y = 0;
            }
        } else if (num72 >= 11) {
            if (npc->frame_counter > (double)tr_rng_next_range(&sim->main_rand, 40, 140, 53988u)) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
        } else if (num72 >= 8) {
            if (npc->frame_counter > 3.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y == num * 9) {
                    float vx = npc->position.x, vy = npc->position.y + (float)(npc->height - 6);
                    int j;
                    if (npc->direction == 1)
                        vx += 30.0f;
                    else
                        vx -= 22.0f;
                    for (j = 0; j < 4; j++) {
                        int32_t ds = 6000;
                        int rc = tr_npc_dust_new(sim, vx, vy, 1, 1, 32, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                                                 1.0f, &ds);
                        if (rc != TR_TICK_OK) {
                            npc->position.x -= npc->net_offset.x;
                            npc->position.y -= npc->net_offset.y;
                            return rc;
                        }
                    }
                }
            }
        } else if (num72 >= 7) {
            if (npc->frame_counter > (double)tr_rng_next_range(&sim->main_rand, 30, 90, 54013u)) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
        } else if (num72 >= 4) {
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
        } else if (num72 >= 1) {
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y >= num * 4 && tr_rng_next_max(&sim->main_rand, 3, 54028u) != 0)
                    npc->frame.y = 0;
            }
        } else if (npc->frame_counter > (double)tr_rng_next_range(&sim->main_rand, 90, 450, 54032u)) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
