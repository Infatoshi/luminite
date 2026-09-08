/* Exact port of Projectile.VanillaAI aiStyle 100 (ProjAIStyleID.MedusaRay).
 * Oracle: Projectile.cs 25386-25387 dispatch, AI_100_Medusa 31583-31709.
 * Census ai_styles.json projectile style=100 types 535.
 *
 * Type 535 is the Medusa Head held projectile. Child rays (type 536,
 * aiStyle 101) stay fail-closed. SoundEngine.PlaySound and Lighting.AddLight
 * are skipped under Main.dedServ. Unknown types fail closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style100_types[] = { 535 };

int tr_projectile_style100_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style100_types) / sizeof(k_style100_types[0]); i++) {
        if (k_style100_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 31697. */
    return (float)3.14159265358979323846;
}

static float math_sign_f(float v)
{
    /* Math.Sign(float) then convert to float. Projectile.cs 31623. */
    if (v < 0.0f)
        return -1.0f;
    if (v > 0.0f)
        return 1.0f;
    return 0.0f;
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float proj_center_x(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float proj_center_y(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static float npc_center_x(const tr_tick_npc_t *n)
{
    return n->position.x + (float)(n->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *n)
{
    return n->position.y + (float)(n->height / 2);
}

static float vec2_distance(float ax, float ay, float bx, float by)
{
    /* Vector2.Distance. Entity.Distance. Entity.cs 179. */
    float dx = ax - bx;
    float dy = ay - by;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static void set_proj_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-81. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static int change_dir(tr_tick_sim_t *sim, tr_tick_player_t *pl, int32_t dir)
{
    float mounted_x;

    /* Player.ChangeDir. Player.cs 35069-35101. */
    if (dir == pl->direction)
        return TR_TICK_OK;
    if (pl->pulley && pl->pulley_dir == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ChangeDir pulleyDir=2 Player.cs 35078");
    }
    pl->direction = dir;
    pl->composite_back_arm.rotation *= -1.0f;
    pl->composite_front_arm.rotation *= -1.0f;
    pl->item_rotation *= -1.0f;
    mounted_x = pl->position.x + (float)(pl->width / 2);
    pl->item_location.x = mounted_x + (mounted_x - pl->item_location.x);
    return TR_TICK_OK;
}

static void set_dummy_item_time(tr_tick_player_t *pl, int32_t frames)
{
    /* Player.SetDummyItemTime. Player.cs 3096-3100. */
    pl->item_animation = frames;
    pl->item_time = frames;
    pl->item_time_max = frames + 1;
}

static int npc_in_range(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                        float px, float py)
{
    int32_t i;
    float pcx;
    float pcy;

    /* Projectile.cs 31641-31647 and 31657-31662. Active slots only; a live
     * chaseable NPC in range is fail-closed (CanBeChasedBy / CanHitLine /
     * CheckMana / NewProjectile 536). */
    pcx = proj_center_x(proj);
    pcy = proj_center_y(proj);
    for (i = 0; i < 200; i++) {
        const tr_tick_npc_t *npc;
        float num4;
        if (i >= sim->npc_count)
            break;
        npc = &sim->npcs[i];
        if (!npc->active)
            continue;
        num4 = vec2_distance(pcx, pcy, npc_center_x(npc), npc_center_y(npc));
        if (num4 >= 320.0f)
            continue;
        (void)px;
        (void)py;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_100_Medusa CanBeChasedBy NPC Projectile.cs 31643");
    }
    return 0;
}

int tr_projectile_ai_style_100(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    float zero_x;
    float zero_y;
    int flag;
    int flag2;
    int rc;
    float vector_x;
    float vector_y;
    float vector2_x;
    float vector2_y;
    int32_t onhand;
    float vector3_x;
    float vector3_y;
    float cx;
    float cy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 100 has no sim");
    if (!tr_projectile_style100_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 100 type=%d Projectile.cs 31585",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_100_Medusa owner=%d Projectile.cs 31585",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    /* Projectile.cs 31585-31587. */
    zero_x = 0.0f;
    zero_y = 0.0f;
    if (proj->type == 535) {
        zero_x = (float)pl->direction * 6.0f;
        zero_y = pl->grav_dir * -14.0f;
        flag = 1;
        flag2 = proj->ai[0] > 0.0f;
        if (!pl->dead)
            proj->time_left = 3;

        if (proj->ai[0] > 0.0f)
            proj->ai[0] -= 1.0f;

        if (flag2) {
            if (proj->frame < 8)
                proj->frame = 8;
            if (proj->frame >= 12)
                proj->frame = 8;
            proj->frame_counter++;
            if (++proj->frame_counter >= 5) {
                proj->frame_counter = 0;
                if (++proj->frame >= 12)
                    proj->frame = 8;
            }
        } else if (++proj->frame_counter >= 5) {
            proj->frame_counter = 0;
            if (++proj->frame >= 8)
                proj->frame = 0;
        }

        /* Projectile.cs 31618-31627. */
        vector_x = sim->world.screen_position.x + (float)sim->world.mouse_x
            - player_center_x(pl);
        vector_y = sim->world.screen_position.y + (float)sim->world.mouse_y
            - player_center_y(pl);
        if (pl->grav_dir == -1.0f)
            vector_y = (float)(sim->world.screen_height - sim->world.mouse_y)
                + sim->world.screen_position.y - player_center_y(pl);
        vector2_x = math_sign_f((vector_x == 0.0f) ? (float)pl->direction
                                                   : vector_x);
        vector2_y = 0.0f;
        (void)vector_y;
        if (vector2_x != proj->velocity.x || vector2_y != proj->velocity.y)
            proj->net_update = 1;
        proj->velocity.x = vector2_x;
        proj->velocity.y = vector2_y;

        /* Projectile.cs 31628-31631. PlaySound skipped under Main.dedServ. */
        proj->sound_delay = flag2 ? 4 : 0;

        /* Projectile.cs 31632-31691. Identity myPlayer is 0. */
        if (sim->world.my_player == proj->owner) {
            float scan_x;
            float scan_y;
            scan_x = player_center_x(pl) + (float)(pl->direction * 4);
            scan_y = player_center_y(pl) + pl->grav_dir * 2.0f;
            if (!pl->channel) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }
            if (!flag2 || fmodf(proj->ai[0], 15.0f) == 0.0f) {
                rc = npc_in_range(sim, proj, scan_x, scan_y);
                if (rc != 0)
                    return rc;
                /* flag3 stays false with no chaseable NPC in range. */
            }
            (void)flag;
        }

        /* Lighting.AddLight skipped under Main.dedServ. Projectile.cs 31694. */
    }

    /* Projectile.cs 31697-31708. */
    proj->rotation = (pl->grav_dir == 1.0f) ? 0.0f : k_pi();
    proj->sprite_direction = proj->direction;
    proj->time_left = 2;
    onhand = pl->body_frame.y / 56;
    if (onhand < 0 || onhand >= 20) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_100_Medusa OffsetsPlayerOnhand index=%d Projectile.cs 31700",
                                (int)onhand);
    }
    vector3_x = sim->world.offsets_player_onhand[onhand].x * 2.0f;
    vector3_y = sim->world.offsets_player_onhand[onhand].y * 2.0f;
    if (pl->direction != 1)
        vector3_x = (float)pl->body_frame.w - vector3_x;
    vector3_x -= ((float)pl->body_frame.w - (float)pl->width) / 2.0f;
    vector3_y -= ((float)pl->body_frame.h - 42.0f) / 2.0f;
    cx = pl->position.x + vector3_x + zero_x - proj->velocity.x;
    cy = pl->position.y + vector3_y + zero_y - proj->velocity.y;
    cx = (float)floor((double)cx);
    cy = (float)floor((double)cy);
    set_proj_center(proj, cx, cy);
    rc = change_dir(sim, pl, proj->direction);
    if (rc != TR_TICK_OK)
        return rc;
    pl->held_proj = proj->who_am_i;
    set_dummy_item_time(pl, 2);
    return TR_TICK_OK;
}
