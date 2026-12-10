/* Exact port of Projectile.VanillaAI aiStyle 170 (ProjAIStyleID.FairyGlowStick).
 * Oracle: Projectile.cs 28744-28746 dispatch, AI_170_FairyGlowstick 32596-32644,
 * style-14 helper that assigns aiStyle 170 at 18421-18422, OnTileCollide
 * stick at 15050-15054, bounce at 15116-15121, Kill 50708 (no type-local
 * body). Census lists no SetDefaults types; Fairy Glowstick (870) starts as
 * aiStyle 14 and switches through that helper.
 *
 * Supported type: 870 (FairyGlowstick). Unknown types fail closed.
 * SoundEngine.PlaySound is a no-op under Main.dedServ / TerraRL_Headless
 * before RNG. Lighting.AddLight / PlotTileArea are presentation.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style170_types[] = { 870 };

int tr_projectile_style170_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style170_types) / sizeof(k_style170_types[0]); i++) {
        if (k_style170_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec_len(tr_tick_vec2_t v)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v)
{
    /* Utils.SafeNormalize -> Vector2.Normalize. Utils.cs 1046-1052,
     * FNA Vector2.cs 712-717. Reciprocal then multiply, not divide. */
    tr_tick_vec2_t z;
    float inv;

    z.x = 0.0f;
    z.y = 0.0f;
    if (v.x == 0.0f && v.y == 0.0f)
        return z;
    if (v.x != v.x || v.y != v.y)
        return z;
    inv = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    z.x = v.x * inv;
    z.y = v.y * inv;
    return z;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB/null catch is
     * false. Inactive, non-solid, solid-top, half-brick, sloped, or
     * actuated tiles are false. */
    const tr_world_t *w;
    uint32_t bits;
    uint16_t t;

    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t])
        return 0;
    if (sim->world.tile_solid_top[t])
        return 0;
    if (bits & TR_STATE_ACTUATED)
        return 0;
    if (bits & TR_STATE_HALF_BLOCK)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    return 1;
}

static int style14_default_gravity(tr_tick_projectile_t *proj)
{
    /* Projectile.cs 18687-18703 and 18851-18852. Type 870 takes the
     * default ground-projectile gravity after the 18421 switch. */
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 5.0f) {
        proj->ai[0] = 5.0f;
        if (proj->velocity.y == 0.0f && proj->velocity.x != 0.0f) {
            proj->velocity.x *= 0.97f;
            if ((double)proj->velocity.x > -0.01
                && (double)proj->velocity.x < 0.01) {
                proj->velocity.x = 0.0f;
                proj->net_update = 1;
            }
        }
        proj->velocity.y += 0.2f;
    }
    proj->rotation += proj->velocity.x * 0.1f;
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_170_from_style14(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 14 type 870 has no sim");
    if (!tr_projectile_style170_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 14 type=%d Projectile.cs 18420",
                                (int)proj->type);
    }

    /* Projectile.cs 18421-18422. */
    if (proj->ai[1] > 0.0f)
        proj->ai_style = 170;

    /* Projectile.cs 18424-18550: type 473/352/346/196/53/277. Type 870
     * takes none of those arms. 18552-18686: type 261/277/378/483/538.
     * Type 870 falls through to the default gravity arm. */
    return style14_default_gravity(proj);
}

int tr_projectile_ai_style_170_style14_on_tile_collide(tr_tick_sim_t *sim,
                                                       tr_tick_projectile_t *proj,
                                                       tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "aiStyle 14 type 870 collide has no sim");
    if (!tr_projectile_style170_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 14 type=%d Projectile.cs 15022",
                                (int)proj->type);
    }

    /* Projectile.cs 15050-15054. Unary minus of lastVelocity. */
    if (proj->ai[1] == 0.0f) {
        if (proj->velocity.x != last.x || proj->velocity.y != last.y) {
            proj->velocity.x = -last.x;
            proj->velocity.y = -last.y;
            proj->ai[1] = 1.0f;
        }
    } else {
        /* Still inside the style-14 collide block; type 870 skips 50/185/
         * 277/480/450 and takes the default -0.5 bounce. Projectile.cs
         * 15082-15088. HandleMovement of the same extra-update already
         * sees aiStyle 170 after the 18421 switch, so this arm is only
         * reachable if ai[1] != 0 without the switch. */
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.5f;
        if (proj->velocity.y != last.y && last.y > 1.0f)
            proj->velocity.y = last.y * -0.5f;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_170_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "type 870 collide has no sim");
    if (!tr_projectile_style170_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide type=%d Projectile.cs 15116",
                                (int)proj->type);
    }

    /* Projectile.cs 15116-15121. After aiStyle 16/68, before default Kill. */
    if (proj->velocity.x != last.x)
        proj->velocity.x = last.x * -0.2f;
    if (proj->velocity.y != last.y && last.y > 0.0f)
        proj->velocity.y = last.y * -0.2f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_170(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t pvec;
    tr_tick_vec2_t zero;
    int32_t px;
    int32_t py;
    int32_t num;
    int32_t num2;
    int32_t frames;
    int32_t i;
    int32_t j;
    float num3;
    float cx;
    float cy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 170 has no sim");
    if (!tr_projectile_style170_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 170 type=%d Projectile.cs 32596",
                                (int)proj->type);
    }

    /* Projectile.cs 32598-32603. Center uses integer half-size. Entity.cs
     * 75-78. ToTileCoordinates is (int)v >> 4. Utils.cs 1035. */
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    px = tr_f32_to_i32(cx) >> 4;
    py = tr_f32_to_i32(cy) >> 4;
    pvec.x = (float)px;
    pvec.y = (float)py;
    num = 10;
    zero.x = 0.0f;
    zero.y = 0.0f;
    num2 = 0;
    num3 = 3.0f;

    /* Projectile.cs 32604-32609. PlaySound(Item28) is skipped under
     * Main.dedServ before RNG. SoundEngine.TML.cs 36-38. */
    if (proj->ai[1] == 1.0f) {
        proj->rotation = 0.0f;
        proj->velocity.x = 0.0f;
        proj->ai[1] = 2.0f;
    }

    /* Projectile.cs 32611-32617. Main.projFrames[870] is 4. Main.cs 7913. */
    proj->frame_counter++;
    if (proj->frame_counter > 4) {
        proj->frame_counter = 0;
        proj->frame++;
        frames = 1;
        if (proj->type >= 0 && proj->type < 1022)
            frames = sim->world.proj_frames[proj->type];
        if (proj->frame >= frames)
            proj->frame = 0;
    }

    /* Projectile.cs 32619-32637. */
    if (vec_len(proj->velocity) > 1.0f && proj->time_left % 10 == 0) {
        for (i = px - num; i < px + num + 1; i++) {
            for (j = py - num; j < py + num + 1; j++) {
                if (solid_tile(sim, i, j)) {
                    tr_tick_vec2_t v;
                    tr_tick_vec2_t n;
                    tr_tick_vec2_t vector2;
                    float remain;
                    float vlen;

                    v.x = pvec.x - (float)i;
                    v.y = pvec.y - (float)j;
                    n = vec_safe_norm(v);
                    vlen = vec_len(v);
                    remain = (float)num - vlen;
                    if (remain < 0.0f)
                        remain = 0.0f;
                    vector2.x = n.x * remain;
                    vector2.y = n.y * remain;
                    vector2.x *= num3;
                    vector2.y *= num3;
                    zero.x += vector2.x;
                    zero.y += vector2.y;
                    num2++;
                }
            }
        }
        if (num2 > 0) {
            /* Vector2 operator /(float) multiplies by 1/divider. */
            float factor = 1.0f / (float)num2;
            zero.x *= factor;
            zero.y *= factor;
        }
        if (vec_len(zero) > 1.0f)
            proj->velocity = zero;
    }

    /* Projectile.cs 32639-32643. */
    proj->velocity.x *= 0.95f;
    proj->velocity.y *= 0.95f;
    if (vec_len(proj->velocity) < 1.0f) {
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        proj->net_update = 1;
    }
    return TR_TICK_OK;
}
