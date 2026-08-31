#include "terraria/wall_frame.h"

enum {
    SITE_WF_FRAME_NUMBER = 5710,
    SITE_WF_WALL21 = 5711,
    TR_WALL_PEARLSTONE_BRICK = 21
};

#define TR_STATE_WALL_COLOR_MASK          UINT32_C(0x00001f00)
#define TR_STATE_WALL_FRAME_NUMBER_SHIFT  15
#define TR_STATE_WALL_FRAME_NUMBER_MASK   UINT32_C(0x00018000)
#define TR_STATE_WALL_FRAME_X_SHIFT       17
#define TR_STATE_WALL_FRAME_X_MASK        UINT32_C(0x001e0000)
#define TR_STATE_WALL_FRAME_Y_SHIFT       21
#define TR_STATE_WALL_FRAME_Y_MASK        UINT32_C(0x00e00000)

/* Framing.wallFrameLookup grid units (vanilla stores these * 36). */
static const int16_t k_wall_frame_lookup[20][4][2] = {
    {{9, 3}, {10, 3}, {11, 3}, {6, 6}},
    {{6, 3}, {7, 3}, {8, 3}, {4, 6}},
    {{12, 0}, {12, 1}, {12, 2}, {12, 5}},
    {{1, 4}, {3, 4}, {5, 4}, {3, 6}},
    {{9, 0}, {9, 1}, {9, 2}, {9, 5}},
    {{0, 4}, {2, 4}, {4, 4}, {2, 6}},
    {{6, 4}, {7, 4}, {8, 4}, {5, 6}},
    {{1, 2}, {2, 2}, {3, 2}, {3, 5}},
    {{6, 0}, {7, 0}, {8, 0}, {6, 5}},
    {{5, 0}, {5, 1}, {5, 2}, {5, 5}},
    {{1, 3}, {3, 3}, {5, 3}, {1, 6}},
    {{4, 0}, {4, 1}, {4, 2}, {4, 5}},
    {{0, 3}, {2, 3}, {4, 3}, {0, 6}},
    {{0, 0}, {0, 1}, {0, 2}, {0, 5}},
    {{1, 0}, {2, 0}, {3, 0}, {1, 5}},
    {{1, 1}, {2, 1}, {3, 1}, {2, 5}},
    {{6, 1}, {7, 1}, {8, 1}, {7, 5}},
    {{6, 2}, {7, 2}, {8, 2}, {8, 5}},
    {{10, 0}, {10, 1}, {10, 2}, {10, 5}},
    {{11, 0}, {11, 1}, {11, 2}, {11, 5}}
};

/* Framing.phlebasTileFrameNumberLookup[j % 4][i % 3] */
static const int k_phlebas[4][3] = {
    {2, 4, 2},
    {1, 3, 1},
    {2, 2, 4},
    {1, 1, 3}
};

/* Framing.lazureTileFrameNumberLookup[i % 2][j % 2] */
static const int k_lazure[2][2] = {
    {1, 3},
    {2, 4}
};

/* Framing.centerWallFrameLookup[i % 3][j % 3] */
static const int k_center[3][3] = {
    {2, 0, 0},
    {0, 1, 4},
    {0, 3, 0}
};

/* Main.wallLargeFrames: 1 = phlebas, 2 = lazure. Copied from Main.cs. */
static const uint8_t k_wall_large_frames[TR_WALL_ID_COUNT] = {
    [146] = 1,
    [147] = 1,
    [167] = 1,
    [179] = 1,
    [185] = 2,
    [224] = 2,
    [274] = 2,
    [323] = 2,
    [324] = 2,
    [325] = 2,
    [326] = 2,
    [327] = 2,
    [328] = 2,
    [329] = 2,
    [330] = 2
};

static int require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width < 2 || w->height < 2)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

bool tr_worldgen_skip_framing_because_of_gen(const tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return false;
    if (sim->generating_world)
        return sim->skip_framing_during_gen;
    return false;
}

static int neighbor_merges(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int active;
    int invisible;
    int merge;

    id = tr_tile_id(w, x, y);
    active = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    merge = (w->wall_type[id] > 0)
        || (active && w->tile_type[id] == (uint16_t)TR_TILE_GLASS);
    if (!merge)
        return 0;
    /* Dedicated-server worldgen: ShouldShowInvisibleWalls is false. */
    invisible = (w->visibility[id] & TR_VIS_WALL_INVISIBLE) != 0;
    if (invisible)
        return 0;
    return 1;
}

static void clear_wall_paint_and_coating(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_WALL_COLOR_MASK;
    w->visibility[id] = (uint8_t)(w->visibility[id]
        & (uint8_t)~(TR_VIS_WALL_FULLBRIGHT | TR_VIS_WALL_INVISIBLE));
}

static void write_wall_frames(tr_world_t *w, size_t id, int32_t style,
                              int32_t frame_number)
{
    uint32_t bits;
    uint32_t fn;
    uint32_t fx;
    uint32_t fy;

    fn = (uint32_t)frame_number & 3u;
    fx = (uint32_t)k_wall_frame_lookup[style][frame_number][0] & 0xfu;
    fy = (uint32_t)k_wall_frame_lookup[style][frame_number][1] & 7u;
    bits = w->state[id].bits;
    bits &= ~(TR_STATE_WALL_FRAME_NUMBER_MASK | TR_STATE_WALL_FRAME_X_MASK
              | TR_STATE_WALL_FRAME_Y_MASK);
    bits |= fn << TR_STATE_WALL_FRAME_NUMBER_SHIFT;
    bits |= fx << TR_STATE_WALL_FRAME_X_SHIFT;
    bits |= fy << TR_STATE_WALL_FRAME_Y_SHIFT;
    w->state[id].bits = bits;
}

int tr_worldgen_wall_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           bool reset_frame)
{
    tr_world_t *w;
    size_t id;
    uint16_t wall;
    int32_t num;
    int32_t num2;
    uint8_t large;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    if (i < 0 || j < 0 || i >= w->width || j >= w->height)
        return TR_WG_ERR_RANGE;
    if (tr_worldgen_skip_framing_because_of_gen(sim))
        return TR_WG_OK;
    if (i <= 0 || j <= 0 || i >= w->width - 1 || j >= w->height - 1)
        return TR_WG_OK;

    id = tr_tile_id(w, i, j);
    if (w->wall_type[id] >= (uint16_t)TR_WALL_ID_COUNT)
        w->wall_type[id] = 0;

    /* UpdateMapTile is presentation and is not ported. */
    wall = w->wall_type[id];
    if (wall == 0) {
        clear_wall_paint_and_coating(w, id);
        return TR_WG_OK;
    }

    num = 0;
    if (j - 1 >= 0 && neighbor_merges(w, i, j - 1))
        num = 1;
    if (i - 1 >= 0 && neighbor_merges(w, i - 1, j))
        num |= 2;
    if (i + 1 <= w->width - 1 && neighbor_merges(w, i + 1, j))
        num |= 4;
    if (j + 1 <= w->height - 1 && neighbor_merges(w, i, j + 1))
        num |= 8;

    large = k_wall_large_frames[wall];
    if (large == 1) {
        num2 = (int32_t)k_phlebas[j % 4][i % 3] - 1;
    } else if (large == 2) {
        num2 = (int32_t)k_lazure[i % 2][j % 2] - 1;
    } else if (reset_frame) {
        num2 = tr_rng_next_range(&sim->gen_rand, 0, 3, SITE_WF_FRAME_NUMBER);
        if (wall == (uint16_t)TR_WALL_PEARLSTONE_BRICK
            && tr_rng_next_max(&sim->gen_rand, 2, SITE_WF_WALL21) == 0)
            num2 = 2;
    } else {
        num2 = (int32_t)((w->state[id].bits >> TR_STATE_WALL_FRAME_NUMBER_SHIFT)
                         & 3u);
    }

    if (num2 < 0 || num2 > 3)
        return TR_WG_ERR_INVAL;

    if (num == 15)
        num += k_center[i % 3][j % 3];

    if (num < 0 || num > 19)
        return TR_WG_ERR_INVAL;

    /* Empty-mod WallLoader.WallFrame returns true. */
    write_wall_frames(w, id, num, num2);
    return TR_WG_OK;
}

/* SquareWallFrame still visits OOB neighbors. Oracle WallFrame no-ops those. */
static int square_cell(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                       bool reset_frame)
{
    int rc;

    rc = tr_worldgen_wall_frame(sim, i, j, reset_frame);
    if (rc == TR_WG_ERR_RANGE)
        return TR_WG_OK;
    return rc;
}

int tr_worldgen_square_wall_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                  bool reset_frame)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (i < 0 || j < 0 || i >= sim->world->width || j >= sim->world->height)
        return TR_WG_ERR_RANGE;

    rc = square_cell(sim, i - 1, j - 1, false);
    if (rc != TR_WG_OK)
        return rc;
    rc = square_cell(sim, i - 1, j, false);
    if (rc != TR_WG_OK)
        return rc;
    rc = square_cell(sim, i - 1, j + 1, false);
    if (rc != TR_WG_OK)
        return rc;
    rc = square_cell(sim, i, j - 1, false);
    if (rc != TR_WG_OK)
        return rc;
    rc = square_cell(sim, i, j, reset_frame);
    if (rc != TR_WG_OK)
        return rc;
    rc = square_cell(sim, i, j + 1, false);
    if (rc != TR_WG_OK)
        return rc;
    rc = square_cell(sim, i + 1, j - 1, false);
    if (rc != TR_WG_OK)
        return rc;
    rc = square_cell(sim, i + 1, j, false);
    if (rc != TR_WG_OK)
        return rc;
    return square_cell(sim, i + 1, j + 1, false);
}
