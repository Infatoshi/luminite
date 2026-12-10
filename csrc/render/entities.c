#include "render.h"

int pr_is_boss_type(int t)
{
    return t == 4 || t == 13 || t == 14 || t == 15 || t == 35 || t == 50
           || t == 113 || t == 114 || t == 222 || t == 266;
}

const char *pr_boss_name(int t)
{
    switch (t) {
    case 4: return "Eye of Cthulhu";
    case 13: case 14: case 15: return "Eater of Worlds";
    case 35: return "Skeletron";
    case 50: return "King Slime";
    case 113: case 114: return "Wall of Flesh";
    case 222: return "Queen Bee";
    case 266: return "Brain of Cthulhu";
    default: return "Boss";
    }
}

void pr_draw_items(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++) {
        const tr_tick_item_t *it = &sim->items[i];
        const la_sprite_t *s;
        int lr, lg, lb;
        float cx, by;
        if (!it->active || it->type <= 0)
            continue;
        cx = it->position.x + (float)it->width * 0.5f;
        by = it->position.y + (float)it->height;
        pr_light_at(sim, cx, by - 4.0f, &lr, &lg, &lb);
        lr = pr_lit_floor(lr, 40);
        lg = pr_lit_floor(lg, 40);
        lb = pr_lit_floor(lb, 40);
        s = pr_spr(pr, "Item_%d", it->type);
        if (s) {
            int sh = s->h > 48 ? 48 : s->h;
            la_blit(&pr->fb, s, 0, 0, s->w, sh,
                    (int)(cx - (float)s->w * 0.5f - pr->cam_x),
                    (int)(by - (float)sh - pr->cam_y),
                    0, lr, lg, lb, 255);
        } else {
            la_fill(&pr->fb, (int)(cx - 4.0f - pr->cam_x), (int)(by - 8.0f - pr->cam_y),
                    8, 8, 255 * lr / 255, 220 * lg / 255, 80 * lb / 255, 255);
        }
    }
}

void pr_draw_gore(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i <= TR_TICK_CS_MAX_GORE; i++) {
        const tr_tick_gore_t *g = &sim->gores[i];
        const la_sprite_t *s;
        int cols, rows, fw, fh, lr, lg, lb;
        if (!g->active || g->type <= 0)
            continue;
        s = pr_spr(pr, "Gore_%d", g->type);
        if (!s)
            continue;
        cols = g->frame_column_count ? (int)g->frame_column_count : 1;
        rows = g->frame_row_count ? (int)g->frame_row_count : 1;
        fw = s->w / cols;
        fh = s->h / rows;
        pr_light_at(sim, g->position[0] + (float)fw * 0.5f,
                    g->position[1] + (float)fh * 0.5f, &lr, &lg, &lb);
        la_blit_rot(&pr->fb, s, (int)g->frame_current_column * fw,
                    (int)g->frame_current_row * fh, fw, fh,
                    g->position[0] + (float)fw * 0.5f - pr->cam_x,
                    g->position[1] + (float)fh * 0.5f - pr->cam_y,
                    (float)fw * 0.5f, (float)fh * 0.5f,
                    g->rotation, g->scale, 0, lr, lg, lb, 255 - g->alpha);
    }
}

void pr_draw_npcs(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        const la_sprite_t *s;
        int fx, fy, fw, fh, lr, lg, lb, tr_c, tg_c, tb_c, a, boss;
        float cx, cy, sc;
        if (!n->active || n->type <= 0)
            continue;
        sc = n->scale > 0.0f ? n->scale : 1.0f;
        cx = n->position.x + (float)n->width * 0.5f;
        boss = n->boss || pr_is_boss_type(n->type);
        pr_light_at(sim, cx, n->position.y + (float)n->height * 0.5f, &lr, &lg, &lb);
        if (boss) {
            lr = pr_lit_floor(lr, 90);
            lg = pr_lit_floor(lg, 90);
            lb = pr_lit_floor(lb, 90);
        }
        s = pr_spr(pr, "NPC_%d", n->type);
        if (!s) {
            la_fill(&pr->fb, (int)(n->position.x - pr->cam_x),
                    (int)(n->position.y - pr->cam_y), n->width, n->height,
                    n->town_npc ? 80 : 220, n->town_npc ? 190 : 70, 90, 255);
            continue;
        }
        fx = n->frame.x;
        fy = n->frame.y;
        fw = n->frame.w;
        fh = n->frame.h;
        if (fw <= 1 || fh <= 1 || fy + fh > s->h) {
            int nfc = (n->type < 688 && sim->world.npc_frame_count[n->type] > 0)
                          ? sim->world.npc_frame_count[n->type] : 1;
            fh = s->h / nfc;
            fw = s->w;
            fx = 0;
            fy = (n->frame.y >= 0 && n->frame.y < nfc) ? n->frame.y * fh : 0;
        }
        cy = n->position.y + (float)n->height - (float)fh * sc * 0.5f + 4.0f + n->gfx_off_y;
        tr_c = lr; tg_c = lg; tb_c = lb;
        if (n->color.r || n->color.g || n->color.b) {
            tr_c = tr_c * (int)n->color.r / 255;
            tg_c = tg_c * (int)n->color.g / 255;
            tb_c = tb_c * (int)n->color.b / 255;
        }
        a = 255 - n->alpha;
        if (a < 40) a = 40;
        la_blit_rot(&pr->fb, s, fx, fy, fw, fh, cx - pr->cam_x, cy - pr->cam_y,
                    (float)fw * 0.5f, (float)fh * 0.5f, n->rotation, sc,
                    n->sprite_direction == 1, tr_c, tg_c, tb_c, a);
        if (n->type == 50) {
            const la_sprite_t *cr = pr_spr(pr, "Extra_%d", 39);
            if (cr)
                la_blit_rot(&pr->fb, cr, 0, 0, cr->w, cr->h, cx - pr->cam_x,
                            cy - pr->cam_y - (float)fh * sc * 0.42f,
                            (float)cr->w * 0.5f, (float)cr->h * 0.5f,
                            0.0f, sc, 0, lr, lg, lb, 255);
        }
    }
}

void pr_draw_projectiles(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    int i;
    for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];
        const la_sprite_t *s;
        int frames, fh, lr, lg, lb, fl, a;
        float cx, cy;
        if (!p->active || p->type <= 0)
            continue;
        cx = p->position.x + (float)p->width * 0.5f;
        cy = p->position.y + (float)p->height * 0.5f + p->gfx_off_y;
        pr_light_at(sim, cx, cy, &lr, &lg, &lb);
        fl = p->light > 0.0f ? 210 : 90;
        lr = pr_lit_floor(lr, fl);
        lg = pr_lit_floor(lg, fl);
        lb = pr_lit_floor(lb, fl);
        a = 255 - p->alpha;
        if (a < 30) a = 30;
        s = pr_spr(pr, "Projectile_%d", p->type);
        if (!s) {
            la_fill(&pr->fb, (int)(cx - 3.0f - pr->cam_x), (int)(cy - 3.0f - pr->cam_y),
                    6, 6, 255, 240, 120, a);
            continue;
        }
        frames = tr_proj_sets_main_proj_frames(p->type);
        if (frames < 1) frames = 1;
        fh = s->h / frames;
        la_blit_rot(&pr->fb, s, 0, (p->frame % frames) * fh, s->w, fh,
                    cx - pr->cam_x, cy - pr->cam_y,
                    (float)s->w * 0.5f, (float)fh * 0.5f,
                    p->rotation, p->scale > 0.0f ? p->scale : 1.0f,
                    p->sprite_direction == -1, lr, lg, lb, a);
    }
}

void pr_draw_dust(pr_state_t *pr, const tr_tick_sim_t *sim)
{
    const la_sprite_t *s = pr_spr(pr, "Dust", 0);
    int i;
    if (!s)
        return;
    for (i = 0; i < TR_TICK_DUST_N; i++) {
        const tr_tick_dust_t *d = &sim->dust[i];
        int lr, lg, lb, a, tr_c, tg_c, tb_c;
        float sx, sy;
        if (!d->active || d->frame_w <= 0 || d->frame_h <= 0)
            continue;
        sx = d->position_x - pr->cam_x;
        sy = d->position_y - pr->cam_y;
        if (sx < -16.0f || sy < -16.0f || sx > (float)(pr->fb.w + 16) || sy > (float)(pr->fb.h + 16))
            continue;
        pr_light_at(sim, d->position_x, d->position_y, &lr, &lg, &lb);
        if (d->no_light) {
            lr = 255; lg = 255; lb = 255;
        }
        tr_c = lr; tg_c = lg; tb_c = lb;
        if (d->color_r || d->color_g || d->color_b) {
            tr_c = tr_c * (int)d->color_r / 255;
            tg_c = tg_c * (int)d->color_g / 255;
            tb_c = tb_c * (int)d->color_b / 255;
        }
        a = 255 - d->alpha;
        if (a <= 0) continue;
        la_blit_rot(&pr->fb, s, d->frame_x, d->frame_y, d->frame_w, d->frame_h,
                    sx, sy, (float)d->frame_w * 0.5f, (float)d->frame_h * 0.5f,
                    d->rotation, d->scale, 0, tr_c, tg_c, tb_c, a);
    }
}

static void pr_player_cell(pr_state_t *pr, const la_sprite_t *s, int col, int row,
                           float dx, float dy, int flip, tr_tick_color_t c,
                           int lr, int lg, int lb, int a)
{
    if (!s)
        return;
    if ((row + 1) * 56 > s->h + 2)
        row = 0;
    la_blit(&pr->fb, s, col * 40, row * 56, 40, 56,
            (int)floorf(dx), (int)floorf(dy), flip,
            (int)c.r * lr / 255, (int)c.g * lg / 255, (int)c.b * lb / 255, a);
}

void pr_draw_player(pr_state_t *pr, const tr_tick_sim_t *sim, int pi)
{
    const tr_tick_player_t *p = &sim->players[pi];
    const tr_tick_color_t white = {255, 255, 255, 255};
    int row, flip, lr, lg, lb, a, arm_col = 2, bob = 0;
    float dx, dy;
    const tr_tick_item_t *held;

    if (!p->active || p->dead)
        return;
    if (p->velocity.y != 0.0f) {
        row = 5;
    } else if (fabsf(p->velocity.x) > 0.1f) {
        pr->walk_acc += fabsf(p->velocity.x) * 1.3f;
        row = 6 + ((int)(pr->walk_acc / 8.0f)) % 14;
        if ((row >= 7 && row <= 9) || (row >= 14 && row <= 16))
            bob = -2;
    } else {
        row = 0;
        pr->walk_acc = 0.0f;
    }
    flip = (p->direction == -1);
    dx = p->position.x + (float)p->width * 0.5f - 20.0f - pr->cam_x;
    dy = p->position.y + (float)p->height - 56.0f + 4.0f + p->gfx_off_y - pr->cam_y;
    pr_light_at(sim, p->position.x + (float)p->width * 0.5f,
                p->position.y + (float)p->height * 0.5f, &lr, &lg, &lb);
    lr = pr_lit_floor(lr, 60);
    lg = pr_lit_floor(lg, 60);
    lb = pr_lit_floor(lb, 60);
    a = p->immune ? 255 - p->immune_alpha : 255;
    if (a < 60) a = 60;

    if (!pr->has_atlas) {
        la_fill(&pr->fb, (int)(p->position.x - pr->cam_x),
                (int)(p->position.y - pr->cam_y), p->width, p->height,
                60, 180, 255, a);
        return;
    }

    held = (p->selected_item >= 0 && p->selected_item < 59)
           ? &p->inventory[p->selected_item] : NULL;
    if (p->item_animation > 0 && held && held->type > 0 && p->item_animation_max > 0) {
        float f = (float)p->item_animation / (float)p->item_animation_max;
        if (held->use_style == 1)
            arm_col = f > 0.666f ? 3 : (f > 0.333f ? 4 : 6);
        else
            arm_col = 5;
    } else if (row == 5) {
        arm_col = 3;
    }

    /* Legs */
    if (p->legs > 0 && pr_spr(pr, "Armor_Legs_%d", p->legs)) {
        pr_player_cell(pr, pr_spr(pr, "Armor_Legs_%d", p->legs), 0, row, dx, dy, flip, white, lr, lg, lb, a);
    } else {
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 10), 0, row, dx, dy, flip, p->skin_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 11), 0, row, dx, dy, flip, p->pants_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 12), 0, row, dx, dy, flip, p->shoe_color, lr, lg, lb, a);
    }
    /* Torso */
    pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 3), 0, 0, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
    if (p->body > 0 && pr_spr(pr, "Armor_Body_%d", p->body)) {
        pr_player_cell(pr, pr_spr(pr, "Armor_Body_%d", p->body), 0, 0, dx, dy + (float)bob, flip, white, lr, lg, lb, a);
    } else {
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 4), 0, 0, dx, dy + (float)bob, flip, p->under_shirt_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 6), 0, 0, dx, dy + (float)bob, flip, p->shirt_color, lr, lg, lb, a);
    }
    /* Head / hair / helmet */
    pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 0), 0, row, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
    pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 1), 0, row, dx, dy + (float)bob, flip, white, lr, lg, lb, a);
    pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 2), 0, row, dx, dy + (float)bob, flip, p->eye_color, lr, lg, lb, a);
    if (p->head > 0 && pr_spr(pr, "Armor_Head_%d", p->head))
        pr_player_cell(pr, pr_spr(pr, "Armor_Head_%d", p->head), 0, row, dx, dy + (float)bob, flip, white, lr, lg, lb, a);
    else
        pr_player_cell(pr, pr_spr(pr, "Player_Hair_%d", p->hair + 1), 0, 0, dx, dy + (float)bob, flip, p->hair_color, lr, lg, lb, a);

    /* Swung or held tool/weapon */
    if (held && held->type > 0) {
        const la_sprite_t *s = pr_spr(pr, "Item_%d", held->type);
        if (s && p->item_animation > 0) {
            float ix = p->item_location.x - pr->cam_x;
            float iy = p->item_location.y - pr->cam_y;
            float sc = held->scale > 0.0f ? held->scale : 1.0f;
            if (held->use_style == 1 || held->use_style == 3)
                la_blit_rot(&pr->fb, s, 0, 0, s->w, s->h, ix, iy,
                            flip ? (float)s->w : 0.0f, (float)s->h,
                            p->item_rotation, sc, flip, lr, lg, lb, 255);
            else
                la_blit_rot(&pr->fb, s, 0, 0, s->w, s->h,
                            ix + (flip ? -(float)s->w * 0.5f : (float)s->w * 0.5f), iy,
                            (float)s->w * 0.5f, (float)s->h * 0.5f,
                            p->item_rotation, sc, flip, lr, lg, lb, 255);
        } else if (s && held->hold_style == 1) {
            /* Held torch glow in hand */
            float hx = dx + (flip ? 10.0f : 30.0f);
            float hy = dy + 28.0f + (float)bob;
            la_blit_rot(&pr->fb, s, 0, 0, s->w, s->h, hx, hy,
                        (float)s->w * 0.5f, (float)s->h * 0.7f,
                        0.0f, 1.0f, flip, 255, 240, 200, 255);
        }
    }

    /* Front arm */
    if (p->body > 0 && pr_spr(pr, "Armor_Body_%d", p->body)) {
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 7), arm_col, 0, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Armor_Body_%d", p->body), arm_col, 0, dx, dy + (float)bob, flip, white, lr, lg, lb, a);
    } else {
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 7), arm_col, 0, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 8), arm_col, 0, dx, dy + (float)bob, flip, p->under_shirt_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 13), arm_col, 0, dx, dy + (float)bob, flip, p->shirt_color, lr, lg, lb, a);
        pr_player_cell(pr, pr_spr(pr, "Player_0_%d", 9), arm_col, 0, dx, dy + (float)bob, flip, p->skin_color, lr, lg, lb, a);
    }
}

/* ---- Full Terraria UI helpers (gated behind --ui 1|0) ------------------ */

