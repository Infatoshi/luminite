#include "render.h"

#if LUMINITE_WITH_UI

const char *pr_item_name(int32_t id, char *buf, size_t cap)
{
    switch (id) {
    case 1:    return "Iron Pickaxe";
    case 2:    return "Dirt Block";
    case 3:    return "Stone Block";
    case 4:    return "Iron Broadsword";
    case 5:    return "Mushroom";
    case 6:    return "Iron Shortsword";
    case 7:    return "Iron Hammer";
    case 8:    return "Torch";
    case 9:    return "Wood";
    case 10:   return "Iron Axe";
    case 11:   return "Iron Ore";
    case 12:   return "Copper Ore";
    case 13:   return "Gold Ore";
    case 14:   return "Silver Ore";
    case 19:   return "Gold Bar";
    case 20:   return "Copper Bar";
    case 21:   return "Silver Bar";
    case 22:   return "Iron Bar";
    case 23:   return "Gel";
    case 24:   return "Wooden Sword";
    case 25:   return "Wooden Door";
    case 26:   return "Stone Wall";
    case 27:   return "Acorn";
    case 28:   return "Lesser Healing Potion";
    case 29:   return "Life Crystal";
    case 30:   return "Dirt Wall";
    case 31:   return "Bottle";
    case 32:   return "Wooden Table";
    case 33:   return "Furnace";
    case 34:   return "Wooden Chair";
    case 35:   return "Iron Anvil";
    case 36:   return "Work Bench";
    case 39:   return "Wooden Bow";
    case 40:   return "Wooden Arrow";
    case 41:   return "Flaming Arrow";
    case 42:   return "Shuriken";
    case 43:   return "Suspicious Looking Eye";
    case 48:   return "Chest";
    case 49:   return "Band of Regeneration";
    case 50:   return "Magic Mirror";
    case 54:   return "Hermes Boots";
    case 55:   return "Enchanted Boomerang";
    case 71:   return "Copper Coin";
    case 72:   return "Silver Coin";
    case 73:   return "Gold Coin";
    case 74:   return "Platinum Coin";
    case 75:   return "Fallen Star";
    case 76:   return "Copper Greaves";
    case 77:   return "Iron Greaves";
    case 78:   return "Silver Greaves";
    case 79:   return "Gold Greaves";
    case 80:   return "Copper Chainmail";
    case 81:   return "Iron Chainmail";
    case 82:   return "Silver Chainmail";
    case 83:   return "Gold Chainmail";
    case 89:   return "Copper Helmet";
    case 90:   return "Iron Helmet";
    case 91:   return "Silver Helmet";
    case 92:   return "Gold Helmet";
    case 93:   return "Wood Wall";
    case 94:   return "Wood Platform";
    case 95:   return "Flintlock Pistol";
    case 96:   return "Musket";
    case 97:   return "Musket Ball";
    case 98:   return "Minishark";
    case 99:   return "Iron Bow";
    case 109:  return "Mana Crystal";
    case 110:  return "Lesser Mana Potion";
    case 133:  return "Clay Block";
    case 150:  return "Cobweb";
    case 154:  return "Bone";
    case 166:  return "Bomb";
    case 167:  return "Dynamite";
    case 168:  return "Grenade";
    case 169:  return "Sand Block";
    case 170:  return "Glass";
    case 172:  return "Ash Block";
    case 176:  return "Mud Block";
    case 188:  return "Healing Potion";
    case 216:  return "Shackle";
    case 274:  return "Dark Lance";
    case 282:  return "Glowstick";
    case 285:  return "Aglet";
    case 289:  return "Regeneration Potion";
    case 290:  return "Swiftness Potion";
    case 292:  return "Ironskin Potion";
    case 306:  return "Gold Chest";
    case 364:  return "Cobalt Ore";
    case 687:  return "Tin Helmet";
    case 688:  return "Tin Chainmail";
    case 689:  return "Tin Greaves";
    case 690:  return "Lead Helmet";
    case 691:  return "Lead Chainmail";
    case 692:  return "Lead Greaves";
    case 693:  return "Tungsten Helmet";
    case 694:  return "Tungsten Chainmail";
    case 695:  return "Tungsten Greaves";
    case 696:  return "Platinum Helmet";
    case 697:  return "Platinum Chainmail";
    case 698:  return "Platinum Greaves";
    case 699:  return "Tin Ore";
    case 700:  return "Lead Ore";
    case 701:  return "Tungsten Ore";
    case 702:  return "Platinum Ore";
    case 703:  return "Tin Bar";
    case 704:  return "Lead Bar";
    case 705:  return "Tungsten Bar";
    case 706:  return "Platinum Bar";
    case 716:  return "Lead Anvil";
    case 727:  return "Wood Helmet";
    case 728:  return "Wood Breastplate";
    case 729:  return "Wood Greaves";
    case 965:  return "Rope";
    case 966:  return "Campfire";
    case 2350: return "Recall Potion";
    case 3485: return "Platinum Pickaxe";
    case 3491: return "Tungsten Pickaxe";
    case 3497: return "Lead Pickaxe";
    case 3505: return "Copper Hammer";
    case 3506: return "Copper Axe";
    case 3507: return "Copper Shortsword";
    case 3508: return "Copper Broadsword";
    case 3509: return "Copper Pickaxe";
    case 3515: return "Silver Pickaxe";
    case 3521: return "Gold Pickaxe";
    default:
        snprintf(buf, cap, "Item #%d", (int)id);
        return buf;
    }
}

static const char *pr_tile_station_name(int32_t tile_id)
{
    switch (tile_id) {
    case 13:  return "Placed Bottle";
    case 14:  return "Table";
    case 15:  return "Chair";
    case 16:  return "Anvil";
    case 17:  return "Furnace";
    case 18:  return "Work Bench";
    case 26:  return "Demon/Crimson Altar";
    case 77:  return "Hellforge";
    case 86:  return "Loom";
    case 94:  return "Keg";
    case 96:  return "Cooking Pot";
    case 101: return "Bookcase";
    case 106: return "Sawmill";
    case 114: return "Tinkerer's Workshop";
    case 133: return "Adamantite/Titanium Forge";
    case 134: return "Mythril/Orichalcum Anvil";
    case 215: return "Campfire";
    case 220: return "Solidifier";
    case 283: return "Heavy Work Bench";
    default:  return "Crafting Station";
    }
}

static void pr_rarity_color(int32_t rare, int *r, int *g, int *b)
{
    switch (rare) {
    case -1: *r = 150; *g = 150; *b = 150; break;
    case 1:  *r = 150; *g = 150; *b = 255; break;
    case 2:  *r = 150; *g = 255; *b = 150; break;
    case 3:  *r = 255; *g = 200; *b = 150; break;
    case 4:  *r = 255; *g = 150; *b = 150; break;
    case 5:  *r = 255; *g = 150; *b = 255; break;
    case 6:  *r = 210; *g = 160; *b = 255; break;
    case 7:  *r = 150; *g = 255; *b = 10;  break;
    case 8:  *r = 255; *g = 255; *b = 10;  break;
    default: *r = 245; *g = 248; *b = 255; break;
    }
}

static const tr_tick_chest_t *pr_find_chest(const tr_tick_sim_t *sim, int32_t chest_idx)
{
    int32_t i;
    if (chest_idx < 0)
        return NULL;
    for (i = 0; i < sim->chest.used && i < TR_TICK_SIM_CHEST_CAP; i++) {
        if (sim->chest.slot[i].index == chest_idx)
            return &sim->chest.slot[i];
    }
    return NULL;
}

static void pr_draw_item_icon(pr_state_t *pr, int32_t item_type, int32_t stack,
                              int cx, int cy, int max_dim)
{
    la_fb_t *fb = &pr->fb;
    char buf[32];
    if (item_type <= 0 || stack <= 0)
        return;
    {
        const la_sprite_t *s = pr_spr(pr, "Item_%d", item_type);
        if (s) {
            int m = s->w > s->h ? s->w : s->h;
            float sc = m > max_dim ? (float)max_dim / (float)m : 1.0f;
            la_blit_rot(fb, s, 0, 0, s->w, s->h,
                        (float)cx, (float)cy,
                        (float)s->w * 0.5f, (float)s->h * 0.5f,
                        0.0f, sc, 0, 255, 255, 255, 255);
        } else {
            int hs = max_dim / 3;
            la_fill(fb, cx - hs, cy - hs, hs * 2, hs * 2, 230, 210, 120, 255);
        }
    }
    if (stack > 1) {
        snprintf(buf, sizeof(buf), "%d", (int)stack);
        pr_text_o(pr, &pr->f9, cx - max_dim / 2, cy + max_dim / 2 - 9, buf, 255, 255, 255, 255);
    }
}

static void pr_draw_slot_box(pr_state_t *pr, int x, int y, int sz,
                             int tint_r, int tint_g, int tint_b, int alpha,
                             int selected, int hovered,
                             const char *corner_lbl,
                             int32_t item_type, int32_t stack)
{
    la_fb_t *fb = &pr->fb;
    const la_sprite_t *back = pr_spr(pr, "Inventory_Back", 0);
    if (back) {
        float sc = (float)sz / (float)(back->w > 0 ? back->w : 52);
        la_blit_rot(fb, back, 0, 0, back->w, back->h,
                    (float)x + (float)sz * 0.5f, (float)y + (float)sz * 0.5f,
                    (float)back->w * 0.5f, (float)back->h * 0.5f,
                    0.0f, sc, 0, tint_r, tint_g, tint_b, alpha);
    } else {
        la_fill(fb, x, y, sz, sz,
                (tint_r * 55) / 255, (tint_g * 75) / 255, (tint_b * 125) / 255, alpha);
        la_rect(fb, x, y, sz, sz, 1, 95, 130, 185, alpha);
    }
    if (selected)
        la_rect(fb, x - 1, y - 1, sz + 2, sz + 2, 1, 255, 225, 90, 255);
    else if (hovered)
        la_rect(fb, x - 1, y - 1, sz + 2, sz + 2, 1, 160, 235, 255, 255);
    if (corner_lbl && corner_lbl[0])
        pr_text_o(pr, &pr->f9, x + 2, y + 1, corner_lbl, 200, 215, 240, 205);
    if (item_type > 0 && stack > 0)
        pr_draw_item_icon(pr, item_type, stack, x + sz / 2, y + sz / 2, sz - 8);
}

static void pr_draw_minimap(pr_state_t *pr, const tr_tick_sim_t *sim,
                            const pr_ui_layout_t *L)
{
    la_fb_t *fb = &pr->fb;
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    int mw = L->map_w, mh = L->map_h;
    int mx0 = L->map_x, my0 = L->map_y;
    int ptx = (int)(p->position.x / 16.0f);
    int pty = (int)(p->position.y / 16.0f);
    int px, py, i;

    la_fill(fb, mx0 - 2, my0 - 2, mw + 4, mh + 4, 10, 14, 24, 210);
    for (py = 0; py < mh; py++) {
        int ty = pty + (py - mh / 2) * 2;
        for (px = 0; px < mw; px++) {
            int tx = ptx + (px - mw / 2) * 2;
            int r = 18, g = 22, b = 34;
            if (tx >= 0 && tx < w->width && ty >= 0 && ty < w->height) {
                size_t id = tr_tile_id(w, tx, ty);
                uint32_t bits = w->state[id].bits;
                if ((bits & TR_STATE_ACTIVE) && !(bits & TR_STATE_ACTUATED)) {
                    pr_fallback_tile_color(w->tile_type[id], &r, &g, &b);
                } else if (w->liquid[id].amount > 32) {
                    int lt = (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
                    if (lt == 1) { r = 235; g = 90; b = 25; }
                    else if (lt == 2) { r = 235; g = 185; b = 40; }
                    else { r = 35; g = 110; b = 215; }
                } else if (w->wall_type[id] > 0) {
                    r = 46; g = 38; b = 34;
                } else if ((double)ty < sim->world.world_surface) {
                    r = sim->world.day_time ? 95 : 18;
                    g = sim->world.day_time ? 155 : 24;
                    b = sim->world.day_time ? 225 : 52;
                } else {
                    r = 20; g = 20; b = 28;
                }
            }
            {
                int sx = mx0 + px, sy = my0 + py;
                if (sx >= 0 && sx < fb->w && sy >= 0 && sy < fb->h) {
                    uint8_t *dst = fb->px + ((size_t)sy * (size_t)fb->w + (size_t)sx) * 4u;
                    dst[0] = (uint8_t)r;
                    dst[1] = (uint8_t)g;
                    dst[2] = (uint8_t)b;
                    dst[3] = 230;
                }
            }
        }
    }

    /* NPC dots on minimap */
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        int dx, dy;
        if (!n->active)
            continue;
        dx = ((int)(n->position.x / 16.0f) - ptx) / 2 + mw / 2;
        dy = ((int)(n->position.y / 16.0f) - pty) / 2 + mh / 2;
        if (dx >= 1 && dx < mw - 1 && dy >= 1 && dy < mh - 1) {
            if (n->boss || pr_is_boss_type(n->type))
                la_fill(fb, mx0 + dx - 1, my0 + dy - 1, 4, 4, 255, 60, 220, 255);
            else if (n->friendly || n->town_npc)
                la_fill(fb, mx0 + dx - 1, my0 + dy - 1, 3, 3, 90, 245, 130, 255);
            else
                la_fill(fb, mx0 + dx, my0 + dy, 2, 2, 245, 70, 70, 240);
        }
    }

    /* Player center marker */
    la_fill(fb, mx0 + mw / 2 - 2, my0 + mh / 2 - 2, 5, 5, 255, 245, 110, 255);
    la_rect(fb, mx0 + mw / 2 - 2, my0 + mh / 2 - 2, 5, 5, 1, 20, 20, 25, 255);
    la_rect(fb, mx0 - 2, my0 - 2, mw + 4, mh + 4, 1, 185, 160, 105, 240);
    pr_text_o(pr, &pr->f9, mx0 + 4, my0 + 2, "Map [M]", 220, 230, 245, 220);
}

static void pr_draw_tooltip(pr_state_t *pr, int mx, int my,
                            int32_t item_type, int32_t recipe_idx)
{
    la_fb_t *fb = &pr->fb;
    char lines[12][96];
    int lr[12], lg[12], lb[12];
    int nlines = 0;
    char nbuf[48];
    int max_w = 0, i, bx, by, bw, bh;

    if (item_type <= 0 || item_type >= (int32_t)tr_item_defaults_count())
        return;

    /* Line 0: Item name with rarity color */
    snprintf(lines[nlines], sizeof(lines[0]), "%s", pr_item_name(item_type, nbuf, sizeof(nbuf)));
    pr_rarity_color(tr_item_defaults_rare((uint32_t)item_type), &lr[nlines], &lg[nlines], &lb[nlines]);
    nlines++;

    {
        int32_t dmg = tr_item_defaults_damage((uint32_t)item_type);
        int32_t pick = tr_item_defaults_pick((uint32_t)item_type);
        int32_t axe = tr_item_defaults_axe((uint32_t)item_type);
        int32_t ham = tr_item_defaults_hammer((uint32_t)item_type);
        int32_t def = tr_item_defaults_defense((uint32_t)item_type);
        int32_t hlife = tr_item_defaults_heal_life((uint32_t)item_type);
        int32_t hmana = tr_item_defaults_heal_mana((uint32_t)item_type);
        int acc = tr_item_defaults_accessory((uint32_t)item_type) ? 1 : 0;
        int equip = acc
            || tr_item_defaults_head_slot((uint32_t)item_type) >= 0
            || tr_item_defaults_body_slot((uint32_t)item_type) >= 0
            || tr_item_defaults_leg_slot((uint32_t)item_type) >= 0;

        if (dmg > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d damage", (int)dmg);
            lr[nlines] = 240; lg[nlines] = 240; lb[nlines] = 240; nlines++;
        }
        if (pick > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d%% pickaxe power", (int)pick);
            lr[nlines] = 215; lg[nlines] = 235; lb[nlines] = 255; nlines++;
        }
        if (axe > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d%% axe power", (int)(axe * 5));
            lr[nlines] = 215; lg[nlines] = 235; lb[nlines] = 255; nlines++;
        }
        if (ham > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d%% hammer power", (int)ham);
            lr[nlines] = 215; lg[nlines] = 235; lb[nlines] = 255; nlines++;
        }
        if (def > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%d defense", (int)def);
            lr[nlines] = 175; lg[nlines] = 240; lb[nlines] = 185; nlines++;
        }
        if (hlife > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "Restores %d life", (int)hlife);
            lr[nlines] = 255; lg[nlines] = 165; lb[nlines] = 165; nlines++;
        }
        if (hmana > 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "Restores %d mana", (int)hmana);
            lr[nlines] = 150; lg[nlines] = 190; lb[nlines] = 255; nlines++;
        }
        if (equip && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "%s", acc ? "Equipable (Accessory)" : "Equipable (Armor)");
            lr[nlines] = 200; lg[nlines] = 225; lb[nlines] = 255; nlines++;
        }
        if (tr_item_defaults_create_tile((uint32_t)item_type) >= 0 && nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "Placeable");
            lr[nlines] = 210; lg[nlines] = 210; lb[nlines] = 210; nlines++;
        }
    }

    /* Recipe ingredients & station */
    if (recipe_idx >= 0 && recipe_idx < TR_RECIPES_COUNT) {
        int32_t req_n = tr_recipes_required_item_count(recipe_idx);
        int32_t tile_n = tr_recipes_required_tile_count(recipe_idx);
        if (nlines < 12) {
            snprintf(lines[nlines], sizeof(lines[0]), "Click to craft (%dx):",
                     (int)tr_recipes_create_item_stack(recipe_idx));
            lr[nlines] = 255; lg[nlines] = 230; lb[nlines] = 120; nlines++;
        }
        for (i = 0; i < req_n && nlines < 11; i++) {
            int32_t rt = tr_recipes_required_item_type(recipe_idx, i);
            int32_t rs = tr_recipes_required_item_stack(recipe_idx, i);
            char ibuf[48];
            if (rt <= 0 || rs <= 0) continue;
            snprintf(lines[nlines], sizeof(lines[0]), "  %dx %s",
                     (int)rs, pr_item_name(rt, ibuf, sizeof(ibuf)));
            lr[nlines] = 200; lg[nlines] = 235; lb[nlines] = 200; nlines++;
        }
        if (tile_n > 0 && nlines < 12) {
            int32_t tid = tr_recipes_required_tile_at(recipe_idx, 0);
            snprintf(lines[nlines], sizeof(lines[0]), "Station: %s", pr_tile_station_name(tid));
            lr[nlines] = 165; lg[nlines] = 205; lb[nlines] = 255; nlines++;
        }
    }

    for (i = 0; i < nlines; i++) {
        int w = pr_text_w(pr, i == 0 ? &pr->f10 : &pr->f9, lines[i]);
        if (w > max_w) max_w = w;
    }
    bw = max_w + 16;
    bh = 12 + nlines * 13;
    bx = mx + 14;
    by = my + 14;
    if (bx + bw > fb->w - 6) bx = mx - bw - 10;
    if (by + bh > fb->h - 22) by = fb->h - bh - 22;
    if (bx < 6) bx = 6;
    if (by < 6) by = 6;

    la_fill(fb, bx, by, bw, bh, 16, 22, 40, 232);
    la_rect(fb, bx, by, bw, bh, 1, 110, 155, 225, 240);
    for (i = 0; i < nlines; i++) {
        pr_text_o(pr, i == 0 ? &pr->f10 : &pr->f9,
                  bx + 8, by + 6 + i * 13, lines[i], lr[i], lg[i], lb[i], 255);
    }
}

/* ---- HUD, Full Inventory UI & F3 debug overlay ------------------------- */

void pr_draw_hud(pr_state_t *pr, const tr_tick_sim_t *sim, const pr_hud_info_t *h)
{
    la_fb_t *fb = &pr->fb;
    const tr_tick_player_t *p = &sim->players[0];
    pr_ui_layout_t L;
    pr_ui_hit_t hov;
    char buf[256];
    char nbuf[48];
    int i, k, r, c;

    if (!h->ui_enabled)
        return;

    pr_ui_layout_compute(fb->w, fb->h, &L);
    hov = pr_ui_hit_test(&L, sim, h->inv_open, h->craft_scroll, h->mouse_sx, h->mouse_sy);

    /* Hovered tile highlight + crosshair (only when cursor is in world) */
    if (hov.kind == PR_HIT_NONE
        && h->mouse_sx >= 0 && h->mouse_sx < fb->w
        && h->mouse_sy >= 0 && h->mouse_sy < fb->h) {
        int32_t htx = (int32_t)floorf((pr->cam_x + (float)h->mouse_sx) / 16.0f);
        int32_t hty = (int32_t)floorf((pr->cam_y + (float)h->mouse_sy) / 16.0f);
        int bx = (int)floorf((float)htx * 16.0f - pr->cam_x);
        int by = (int)floorf((float)hty * 16.0f - pr->cam_y);
        la_rect(fb, bx, by, 16, 16, 1, 255, 240, 140, 110);
        la_fill(fb, h->mouse_sx - 6, h->mouse_sy, 5, 1, 255, 255, 255, 210);
        la_fill(fb, h->mouse_sx + 2, h->mouse_sy, 5, 1, 255, 255, 255, 210);
        la_fill(fb, h->mouse_sx, h->mouse_sy - 6, 1, 5, 255, 255, 255, 210);
        la_fill(fb, h->mouse_sx, h->mouse_sy + 2, 1, 5, 255, 255, 255, 210);
    }

    /* Hotbar (closed) OR Full 5x10 Inventory + Coins/Ammo/Trash + Crafting + Equip + Chest */
    if (!h->inv_open) {
        int32_t sel_type = (p->selected_item >= 0 && p->selected_item < 58)
            ? p->inventory[p->selected_item].type : 0;
        for (i = 0; i < 10; i++) {
            const tr_tick_item_t *it = &p->inventory[i];
            int sel = (i == p->selected_item);
            int is_hov = (hov.kind == PR_HIT_INV && hov.index == i);
            char clbl[4];
            snprintf(clbl, sizeof(clbl), "%d", (i + 1) % 10);
            pr_draw_slot_box(pr, L.inv_x + i * L.inv_pitch, L.inv_y, L.inv_sz,
                             255, 255, 255, sel ? 245 : 195, sel, is_hov,
                             clbl, it->type, it->stack);
        }
        if (sel_type > 0)
            snprintf(buf, sizeof(buf), "%s", pr_item_name(sel_type, nbuf, sizeof(nbuf)));
        else
            snprintf(buf, sizeof(buf), "Empty Hand");
        pr_text_o(pr, &pr->f10, L.inv_x, 5, buf, 245, 248, 255, 255);
    } else {
        /* Inventory panel backdrop */
        la_fill(fb, L.inv_x - 6, L.inv_y - 18,
                10 * L.inv_pitch + 96, 5 * L.inv_pitch + 24, 14, 20, 38, 170);
        la_rect(fb, L.inv_x - 6, L.inv_y - 18,
                10 * L.inv_pitch + 96, 5 * L.inv_pitch + 24, 1, 80, 120, 195, 200);
        pr_text_o(pr, &pr->f10, L.inv_x, L.inv_y - 15, "Inventory", 240, 245, 255, 255);

        /* 5x10 Main inventory (0..49) */
        for (r = 0; r < 5; r++) {
            for (c = 0; c < 10; c++) {
                int idx = r * 10 + c;
                const tr_tick_item_t *it = &p->inventory[idx];
                int sel = (idx == p->selected_item);
                int is_hov = (hov.kind == PR_HIT_INV && hov.index == idx);
                char clbl[4] = "";
                if (r == 0) snprintf(clbl, sizeof(clbl), "%d", (c + 1) % 10);
                pr_draw_slot_box(pr, L.inv_x + c * L.inv_pitch, L.inv_y + r * L.inv_pitch,
                                 L.inv_sz, 235, 240, 255, sel ? 245 : 210, sel, is_hov,
                                 clbl, it->type, it->stack);
            }
        }

        /* Coins (50..53) & Ammo (54..57) */
        pr_text_o(pr, &pr->f9, L.coin_x, L.coin_y - 12, "Coins", 255, 225, 130, 240);
        pr_text_o(pr, &pr->f9, L.ammo_x, L.ammo_y - 12, "Ammo", 165, 220, 255, 240);
        for (r = 0; r < 4; r++) {
            const tr_tick_item_t *ci = &p->inventory[50 + r];
            const tr_tick_item_t *ai = &p->inventory[54 + r];
            pr_draw_slot_box(pr, L.coin_x, L.coin_y + r * L.small_pitch, L.small_sz,
                             255, 230, 165, 205, 0,
                             hov.kind == PR_HIT_INV && hov.index == 50 + r,
                             NULL, ci->type, ci->stack);
            pr_draw_slot_box(pr, L.ammo_x, L.ammo_y + r * L.small_pitch, L.small_sz,
                             195, 225, 255, 205, 0,
                             hov.kind == PR_HIT_INV && hov.index == 54 + r,
                             NULL, ai->type, ai->stack);
        }

        /* Trash slot */
        pr_draw_slot_box(pr, L.trash_x, L.trash_y, L.trash_sz,
                         245, 140, 140, 215, 0, hov.kind == PR_HIT_TRASH,
                         "X",
                         h->trash_item ? h->trash_item->type : 0,
                         h->trash_item ? h->trash_item->stack : 0);
        pr_text_o(pr, &pr->f9, L.trash_x + L.trash_sz + 4, L.trash_y + 10, "Trash",
                  235, 165, 165, 220);

        /* Crafting panel (Bottom-Left) */
        {
            int cw = L.craft_cols * L.craft_pitch + 12;
            int ch = L.craft_rows * L.craft_pitch + 28;
            la_fill(fb, L.craft_x - 6, L.craft_y - 22, cw, ch, 14, 20, 38, 175);
            la_rect(fb, L.craft_x - 6, L.craft_y - 22, cw, ch, 1, 80, 120, 195, 210);
            snprintf(buf, sizeof(buf), "Crafting (%d available)", (int)sim->world.num_available_recipes);
            pr_text_o(pr, &pr->f10, L.craft_x, L.craft_y - 18, buf, 255, 235, 145, 255);

            /* Scroll Up / Down buttons */
            la_fill(fb, L.craft_up_x, L.craft_up_y, L.craft_btn_w, L.craft_btn_h,
                    hov.kind == PR_HIT_CRAFT_UP ? 75 : 42, 65, 110, 230);
            la_rect(fb, L.craft_up_x, L.craft_up_y, L.craft_btn_w, L.craft_btn_h, 1, 130, 170, 230, 230);
            pr_text_o(pr, &pr->f9, L.craft_up_x + 5, L.craft_up_y + 2, "Up", 235, 240, 255, 255);

            la_fill(fb, L.craft_dn_x, L.craft_dn_y, L.craft_btn_w, L.craft_btn_h,
                    hov.kind == PR_HIT_CRAFT_DN ? 75 : 42, 65, 110, 230);
            la_rect(fb, L.craft_dn_x, L.craft_dn_y, L.craft_btn_w, L.craft_btn_h, 1, 130, 170, 230, 230);
            pr_text_o(pr, &pr->f9, L.craft_dn_x + 5, L.craft_dn_y + 2, "Dn", 235, 240, 255, 255);

            if (sim->world.num_available_recipes == 0) {
                pr_text_o(pr, &pr->f9, L.craft_x + 6, L.craft_y + 12,
                          "Gather Wood, Gel, Stone, or Ore to unlock recipes.",
                          185, 200, 225, 220);
            } else {
                for (r = 0; r < L.craft_rows; r++) {
                    for (c = 0; c < L.craft_cols; c++) {
                        int idx = (h->craft_scroll + r) * L.craft_cols + c;
                        int sx = L.craft_x + c * L.craft_pitch;
                        int sy = L.craft_y + r * L.craft_pitch;
                        int32_t ctype = 0, cstack = 0;
                        if (idx >= 0 && idx < sim->world.num_available_recipes) {
                            int32_t ri = sim->world.available_recipe[idx];
                            if (ri >= 0 && ri < TR_RECIPES_COUNT) {
                                ctype = tr_recipes_create_item_type(ri);
                                cstack = tr_recipes_create_item_stack(ri);
                            }
                        }
                        if (ctype > 0) {
                            pr_draw_slot_box(pr, sx, sy, L.craft_sz,
                                             185, 235, 205, 220, 0,
                                             hov.kind == PR_HIT_CRAFT && hov.index == idx,
                                             NULL, ctype, cstack);
                        }
                    }
                }
            }
        }

        /* Equipment panel (Right side: Armor 0..2, Accessories 3..7 + Defense badge) */
        {
            static const char *const k_arm_lbl[3] = { "H", "B", "L" };
            int32_t def = tr_player_stat_defense(sim, p);
            int ew = 2 * L.eq_pitch + 12;
            int eh = 5 * L.eq_pitch + 28;
            la_fill(fb, L.eq_x - 6, L.eq_y - 22, ew, eh, 14, 20, 38, 175);
            la_rect(fb, L.eq_x - 6, L.eq_y - 22, ew, eh, 1, 80, 120, 195, 210);
            pr_text_o(pr, &pr->f9, L.eq_x, L.eq_y - 17, "Equip", 230, 240, 255, 255);

            for (r = 0; r < 3; r++) {
                pr_draw_slot_box(pr, L.eq_x, L.eq_y + r * L.eq_pitch, L.eq_sz,
                                 190, 245, 205, 215, 0,
                                 hov.kind == PR_HIT_ARMOR && hov.index == r,
                                 k_arm_lbl[r], p->armor_type[r], p->armor_stack[r]);
            }
            /* Defense shield badge under armor column */
            la_fill(fb, L.eq_x, L.eq_y + 3 * L.eq_pitch + 4, L.eq_sz, 36, 42, 56, 82, 230);
            la_rect(fb, L.eq_x, L.eq_y + 3 * L.eq_pitch + 4, L.eq_sz, 36, 1, 165, 195, 235, 240);
            pr_text_o(pr, &pr->f9, L.eq_x + 4, L.eq_y + 3 * L.eq_pitch + 8, "DEF", 180, 220, 255, 255);
            snprintf(buf, sizeof(buf), "%d", (int)def);
            pr_text_o(pr, &pr->f10, L.eq_x + 8, L.eq_y + 3 * L.eq_pitch + 21, buf, 255, 245, 170, 255);

            for (r = 0; r < 5; r++) {
                int ak = 3 + r;
                pr_draw_slot_box(pr, L.eq_x + L.eq_pitch, L.eq_y + r * L.eq_pitch, L.eq_sz,
                                 195, 220, 255, 215, 0,
                                 hov.kind == PR_HIT_ARMOR && hov.index == ak,
                                 "A", p->armor_type[ak], p->armor_stack[ak]);
            }
        }

        /* Open Chest panel (4x10) */
        if (p->chest >= 0) {
            const tr_tick_chest_t *ch = pr_find_chest(sim, p->chest);
            if (ch) {
                int cw = 10 * L.chest_pitch + 12;
                int chh = 4 * L.chest_pitch + 28;
                la_fill(fb, L.chest_x - 6, L.chest_y - 22, cw, chh, 24, 20, 14, 190);
                la_rect(fb, L.chest_x - 6, L.chest_y - 22, cw, chh, 1, 205, 170, 105, 225);
                pr_text_o(pr, &pr->f10, L.chest_x, L.chest_y - 18,
                          (ch->has_name && ch->name[0]) ? ch->name : "Chest",
                          255, 230, 155, 255);

                la_fill(fb, L.chest_loot_x, L.chest_loot_y, L.chest_btn_w, L.chest_btn_h,
                        hov.kind == PR_HIT_CHEST_LOOT ? 95 : 58, 72, 48, 235);
                la_rect(fb, L.chest_loot_x, L.chest_loot_y, L.chest_btn_w, L.chest_btn_h, 1, 195, 175, 115, 235);
                pr_text_o(pr, &pr->f9, L.chest_loot_x + 6, L.chest_loot_y + 3, "Loot All", 240, 250, 215, 255);

                la_fill(fb, L.chest_dep_x, L.chest_dep_y, L.chest_btn_w, L.chest_btn_h,
                        hov.kind == PR_HIT_CHEST_DEP ? 95 : 58, 65, 90, 235);
                la_rect(fb, L.chest_dep_x, L.chest_dep_y, L.chest_btn_w, L.chest_btn_h, 1, 165, 185, 230, 235);
                pr_text_o(pr, &pr->f9, L.chest_dep_x + 4, L.chest_dep_y + 3, "Deposit", 225, 235, 255, 255);

                la_fill(fb, L.chest_cls_x, L.chest_cls_y, 44, L.chest_btn_h,
                        hov.kind == PR_HIT_CHEST_CLOSE ? 120 : 85, 42, 42, 235);
                la_rect(fb, L.chest_cls_x, L.chest_cls_y, 44, L.chest_btn_h, 1, 220, 130, 130, 235);
                pr_text_o(pr, &pr->f9, L.chest_cls_x + 6, L.chest_cls_y + 3, "Close", 255, 225, 225, 255);

                for (r = 0; r < 4; r++) {
                    for (c = 0; c < 10; c++) {
                        int idx = r * 10 + c;
                        const tr_tick_chest_item_t *ci = &ch->item[idx];
                        pr_draw_slot_box(pr, L.chest_x + c * L.chest_pitch,
                                         L.chest_y + r * L.chest_pitch, L.chest_sz,
                                         255, 225, 170, 215, 0,
                                         hov.kind == PR_HIT_CHEST && hov.index == idx,
                                         NULL,
                                         ci->present ? ci->type : 0,
                                         ci->present ? ci->stack : 0);
                    }
                }
            }
        }
    }

    /* Hearts + Mana (top-right) */
    {
        const la_sprite_t *heart = pr_spr(pr, "Heart", 0);
        const la_sprite_t *mana = pr_spr(pr, "Mana", 0);
        int maxh = p->stat_life_max2 / 20;
        int life = p->stat_life;
        int x0 = fb->w - 28 - 10 * 16;
        snprintf(buf, sizeof(buf), "Life: %d/%d", p->stat_life, p->stat_life_max2);
        pr_text_o(pr, &pr->f10, x0, 4, buf, 255, 240, 240, 255);
        for (k = 0; k < maxh; k++) {
            int hx = x0 + (k % 10) * 16;
            int hy = 20 + (k / 10) * 16;
            int hp = life - k * 20;
            float fr = hp >= 20 ? 1.0f : (hp <= 0 ? 0.0f : (float)hp / 20.0f);
            if (heart) {
                la_blit_rot(fb, heart, 0, 0, heart->w, heart->h,
                            (float)hx + 7.0f, (float)hy + 7.0f,
                            (float)heart->w * 0.5f, (float)heart->h * 0.5f,
                            0.0f, 0.68f, 0, 255, 255, 255,
                            fr > 0.0f ? 110 + (int)(145.0f * fr) : 50);
            } else {
                la_fill(fb, hx, hy, 12, 12, 220, 40, 50, fr > 0.0f ? 255 : 60);
            }
        }
        if (p->stat_mana_max2 > 0) {
            int ns = p->stat_mana_max2 / 20;
            for (k = 0; k < ns; k++) {
                int mp = p->stat_mana - k * 20;
                if (mana) {
                    la_blit_rot(fb, mana, 0, 0, mana->w, mana->h,
                                (float)(fb->w - 14), 26.0f + (float)k * 16.0f,
                                (float)mana->w * 0.5f, (float)mana->h * 0.5f,
                                0.0f, 0.65f, 0, 255, 255, 255, mp > 0 ? 255 : 70);
                }
            }
        }
    }

    /* Minimap (top-right, M toggle) */
    if (h->show_minimap)
        pr_draw_minimap(pr, sim, &L);

    /* Boss HP bar */
    {
        int bi = -1, blife = 0, blmax = 0;
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            if (n->active && (n->boss || pr_is_boss_type(n->type)) && n->life_max > 0) {
                if (bi < 0) bi = i;
                if (n->type == sim->npcs[bi].type || (n->type >= 13 && n->type <= 15)) {
                    blife += n->life;
                    blmax += n->life_max;
                }
            }
        }
        if (bi >= 0 && blmax > 0) {
            int bw = fb->w * 3 / 8;
            int bx = (fb->w - bw) / 2;
            int by = fb->h - 42;
            int fill = (int)((int64_t)bw * blife / blmax);
            la_fill(fb, bx - 2, by - 2, bw + 4, 14, 20, 12, 12, 230);
            la_fill(fb, bx, by, bw, 10, 70, 20, 20, 255);
            la_fill(fb, bx, by, fill, 10, 220, 40, 40, 255);
            la_fill(fb, bx, by, fill, 2, 255, 130, 120, 255);
            la_rect(fb, bx - 2, by - 2, bw + 4, 14, 1, 200, 170, 120, 255);
            snprintf(buf, sizeof(buf), "%s  %d/%d", pr_boss_name(sim->npcs[bi].type), blife, blmax);
            pr_text_o(pr, &pr->f10, (fb->w - pr_text_w(pr, &pr->f10, buf)) / 2, by - 16,
                      buf, 255, 235, 200, 255);
        }
    }

    /* Town NPC dialogue box */
    if (h->npc_talk_name && h->npc_talk_name[0] && h->npc_talk_text && h->npc_talk_text[0]) {
        la_fill(fb, L.npc_x, L.npc_y, L.npc_w, L.npc_h, 16, 22, 42, 225);
        la_rect(fb, L.npc_x, L.npc_y, L.npc_w, L.npc_h, 1, 130, 170, 235, 240);
        pr_text_o(pr, &pr->f10, L.npc_x + 10, L.npc_y + 8, h->npc_talk_name, 255, 230, 140, 255);
        pr_text_o(pr, &pr->f9, L.npc_x + 10, L.npc_y + 26, h->npc_talk_text, 235, 240, 250, 255);
        pr_text_o(pr, &pr->f9, L.npc_x + 10, L.npc_y + L.npc_h - 16,
                  "Press Esc or right-click away to close", 160, 185, 220, 220);
    }

    /* Quick-craft / action toast */
    if (h->toast_msg && h->toast_msg[0] && h->toast_ttl > 0) {
        int tw = pr_text_w(pr, &pr->f10, h->toast_msg);
        int tx = (fb->w - tw) / 2;
        int ty = h->inv_open ? 4 : 62;
        int ta = h->toast_ttl > 30 ? 255 : h->toast_ttl * 8;
        la_fill(fb, tx - 8, ty - 3, tw + 16, 18, 15, 35, 20, ta * 3 / 4);
        la_rect(fb, tx - 8, ty - 3, tw + 16, 18, 1, 120, 235, 140, ta);
        pr_text_o(pr, &pr->f10, tx, ty, h->toast_msg, 180, 255, 190, ta);
    }

#if LUMINITE_WITH_F3
    /* Toggleable F3 Debug / Parity HUD */
    if (h->show_f3) {
        int px = h->inv_open ? 444 : 10;
        int py = h->inv_open ? 22 : 62;
        int pw = 330, ph = 152;
        int active_npcs = 0, active_projs = 0, active_items = 0, active_dust = 0;
        int tx = (int)(p->position.x / 16.0f);
        int ty = (int)(p->position.y / 16.0f);
        const char *depth = (double)ty < sim->world.world_surface ? "Surface"
                            : ((double)ty < sim->world.rock_layer ? "Underground"
                            : (ty < sim->world.max_tiles_y - 200 ? "Cavern" : "Underworld"));
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++)
            if (sim->npcs[i].active) active_npcs++;
        for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++)
            if (sim->projectiles[i].active) active_projs++;
        for (i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++)
            if (sim->items[i].active) active_items++;
        for (i = 0; i < TR_TICK_DUST_N; i++)
            if (sim->dust[i].active) active_dust++;

        la_fill(fb, px, py, pw, ph, 10, 14, 22, 195);
        la_rect(fb, px, py, pw, ph, 1, 90, 150, 220, 210);

        snprintf(buf, sizeof(buf), "F3 LUMINITE PARITY HUD  (client=%d)", h->client_on);
        pr_text_o(pr, &pr->f10, px + 8, py + 6, buf, 130, 220, 255, 255);

        snprintf(buf, sizeof(buf), "FPS: %.1f  |  Tick: %d  |  Sim: %.1f us/tick",
                 h->fps, h->tick, h->tick_us);
        pr_text_o(pr, &pr->f9, px + 8, py + 24, buf, 235, 240, 245, 255);

        snprintf(buf, sizeof(buf), "Pos: tile (%d, %d)  vel (%.2f, %.2f)  [%s]",
                 tx, ty, (double)p->velocity.x, (double)p->velocity.y, depth);
        pr_text_o(pr, &pr->f9, px + 8, py + 38, buf, 220, 235, 220, 255);

        snprintf(buf, sizeof(buf), "Time: %s %.0f  |  Entities: NPC %d Proj %d Item %d Dust %d",
                 sim->world.day_time ? "Day" : "Night", sim->world.time,
                 active_npcs, active_projs, active_items, active_dust);
        pr_text_o(pr, &pr->f9, px + 8, py + 52, buf, 225, 225, 200, 255);

        snprintf(buf, sizeof(buf), "Main.rand draws: %llu  |  Def: %d  Life: %d/%d",
                 (unsigned long long)sim->main_rand.draw_count,
                 (int)tr_player_stat_defense(sim, p),
                 p->stat_life, p->stat_life_max2);
        pr_text_o(pr, &pr->f9, px + 8, py + 66, buf, 200, 220, 255, 255);

        snprintf(buf, sizeof(buf), "Mats: Wood %d  Stone %d  Ore %d  Bars %d  Armor %d/3",
                 h->wood, h->stone, h->ore, h->bars, h->armor_pieces);
        pr_text_o(pr, &pr->f9, px + 8, py + 82, buf, 240, 220, 175, 255);

        snprintf(buf, sizeof(buf), "Stations: WB[%c] Furnace[%c] Anvil[%c]",
                 h->has_wb ? 'X' : ' ', h->has_furnace ? 'X' : ' ',
                 h->has_anvil ? 'X' : ' ');
        pr_text_o(pr, &pr->f9, px + 8, py + 96, buf, 200, 245, 190, 255);

        snprintf(buf, sizeof(buf), "Quick-Craft [C]: %s",
                 (h->next_craft_name && h->next_craft_name[0])
                     ? h->next_craft_name : "(gather wood/gel/stone/ore)");
        pr_text_o(pr, &pr->f9, px + 8, py + 112, buf, 255, 235, 130, 255);

        if (h->prof && h->prof->ticks > 0) {
            double dt = (double)h->prof->ticks * 1000.0;
            snprintf(buf, sizeof(buf), "Prof us: cli %.1f plr %.1f npc %.1f wrd %.1f liq %.1f",
                     (double)h->prof->client_frame_ns / dt,
                     (double)h->prof->player_update_ns / dt,
                     (double)h->prof->npc_update_ns / dt,
                     (double)h->prof->world_tile_update_ns / dt,
                     (double)h->prof->liquid_update_ns / dt);
            pr_text_o(pr, &pr->f9, px + 8, py + 128, buf, 180, 215, 245, 255);
        }
    }

#endif

    /* Bottom controls bar */
    {
        const char *bar = h->inv_open
            ? "LMB: Pick/Place/Craft  RMB: Split 1  Shift+LMB: Quick-Equip/Trash  Esc/I: Close Inv  M: Map  F3: HUD  F10/Cmd+Q: Quit"
            : "WASD/Space: Move  LMB: Use  RMB: Interact  1-0/Wheel: Hotbar  Esc/I: Inventory  M: Map  C: Quick-Craft  F3: HUD  R: Reset";
        la_fill(fb, 0, fb->h - 18, fb->w, 18, 0, 0, 0, 165);
        pr_text_o(pr, &pr->f9, 8, fb->h - 14, bar, 215, 225, 235, 255);
    }

    /* Hover Tooltip (drawn on top of panels) */
    if (!h->cursor_item || h->cursor_item->type <= 0) {
        if (hov.kind == PR_HIT_INV && hov.index >= 0 && hov.index < 58) {
            const tr_tick_item_t *it = &p->inventory[hov.index];
            if (it->type > 0 && it->stack > 0)
                pr_draw_tooltip(pr, h->mouse_sx, h->mouse_sy, it->type, -1);
        } else if (hov.kind == PR_HIT_ARMOR && hov.index >= 0 && hov.index < 8) {
            if (p->armor_type[hov.index] > 0 && p->armor_stack[hov.index] > 0)
                pr_draw_tooltip(pr, h->mouse_sx, h->mouse_sy, p->armor_type[hov.index], -1);
        } else if (hov.kind == PR_HIT_CRAFT && hov.index >= 0
                   && hov.index < sim->world.num_available_recipes) {
            int32_t ri = sim->world.available_recipe[hov.index];
            if (ri >= 0 && ri < TR_RECIPES_COUNT)
                pr_draw_tooltip(pr, h->mouse_sx, h->mouse_sy,
                                tr_recipes_create_item_type(ri), ri);
        } else if (hov.kind == PR_HIT_CHEST && p->chest >= 0) {
            const tr_tick_chest_t *ch = pr_find_chest(sim, p->chest);
            if (ch && hov.index >= 0 && hov.index < TR_TICK_SIM_CHEST_SLOTS
                && ch->item[hov.index].present && ch->item[hov.index].type > 0) {
                pr_draw_tooltip(pr, h->mouse_sx, h->mouse_sy, ch->item[hov.index].type, -1);
            }
        }
    }

    /* Held cursor item (drawn very last, right under mouse cursor) */
    if (h->cursor_item && h->cursor_item->type > 0 && h->cursor_item->stack > 0) {
        pr_draw_item_icon(pr, h->cursor_item->type, h->cursor_item->stack,
                          h->mouse_sx + 10, h->mouse_sy + 10, 26);
    }
}


#else

const char *pr_item_name(int32_t id, char *buf, size_t cap)
{
    snprintf(buf, cap, "Item #%d", (int)id);
    return buf;
}

void pr_draw_hud(pr_state_t *pr, const tr_tick_sim_t *sim, const pr_hud_info_t *h)
{
    (void)pr; (void)sim; (void)h;
}

#endif
