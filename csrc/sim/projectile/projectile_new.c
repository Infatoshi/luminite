/* Projectile.NewProjectile slot choice and SetDefaults via the generated table.
 * Oracle: Projectile.cs 9159-9378. Register only types a fixture reaches. */

#include "terraria/projectile/projectile.h"
#include "terraria/player/player.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/projectile_defaults.h"

#include <stdio.h>
#include <string.h>

enum { TR_PROJ_TRAIL_SLOTS = 1001, TR_PROJ_TRAIL_MAX = 120 };

/* Grown trail arrays, one buffer per projectile slot and array (oldPos,
 * oldRot, oldSpriteDirection), reused when the slot is reused (critters
 * lane: the old 8-buffer pool ran out under the Empress bolt volleys). */
typedef tr_ck_value_t proj_trail_rows_t[3][TR_PROJ_TRAIL_MAX];
/* Per-sim pool 29 (tr_tick_sim_pool; npc-combat id table in npc_shell.c). */

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static int resize_trail_array(tr_tick_sim_t *sim, tr_ck_value_t *arr, uint8_t kind, int32_t want, int32_t pslot,
                              int which)
{
    int32_t i;
    tr_ck_value_t *dst;

    /* Projectile.SetDefaults resizes oldPos/oldRot/oldSpriteDirection to
     * ProjectileID.Sets.TrailCacheLength. Projectile.cs 544-556 / 977=30. */
    if (!arr || arr->kind != TR_CK_KIND_ARRAY)
        return 0;
    if (want < 0 || want > TR_PROJ_TRAIL_MAX)
        return -1;
    if (want <= arr->n) {
        arr->n = want;
        if (arr->u.seq.lengths)
            arr->u.seq.lengths[0] = want;
        /* The arrays are then zeroed. Projectile.cs 551-556. */
        for (i = 0; i < want && arr->u.seq.items; i++) {
            if (arr->u.seq.items[i].kind == kind)
                memset(&arr->u.seq.items[i].u, 0, sizeof(arr->u.seq.items[i].u));
        }
        return 0;
    }
    if (pslot < 0 || pslot >= TR_PROJ_TRAIL_SLOTS)
        return -1;
    {
        proj_trail_rows_t *s_trail_buf =
            tr_tick_sim_pool(sim, 29, sizeof(proj_trail_rows_t) * TR_PROJ_TRAIL_SLOTS);

        if (!s_trail_buf)
            return -1;
        dst = s_trail_buf[pslot][which];
    }
    for (i = 0; i < want; i++) {
        /* Array.Resize then zero (Projectile.cs 545-556). */
        if (i < arr->n && arr->u.seq.items)
            dst[i] = arr->u.seq.items[i];  /* no-op when already in dst */
        else {
            memset(&dst[i], 0, sizeof(dst[i]));
            dst[i].kind = kind;
        }
        if (dst[i].kind == kind)
            memset(&dst[i].u, 0, sizeof(dst[i].u));
    }
    arr->u.seq.items = dst;
    arr->n = want;
    if (arr->u.seq.lengths)
        arr->u.seq.lengths[0] = want;
    return 0;
}

static int apply_trail_cache_length(tr_tick_sim_t *sim, int32_t slot, int32_t type)
{
    tr_ck_value_t *obj;
    int32_t want;

    if (!sim->ck || !sim->ck->projectiles.objects)
        return TR_TICK_OK;
    if (slot < 0 || slot >= sim->ck->projectiles.count)
        return TR_TICK_OK;
    obj = &sim->ck->projectiles.objects[slot];
    want = tr_projectile_defaults_oldPos_count(type);
    if (want <= 0)
        want = 10;
    if (resize_trail_array(sim, ck_obj_field(obj, "oldPos"), TR_CK_KIND_VEC2, want, slot, 0) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "oldPos TrailCacheLength Projectile.cs 544");
    if (resize_trail_array(sim, ck_obj_field(obj, "oldRot"), TR_CK_KIND_F32, want, slot, 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "oldRot TrailCacheLength Projectile.cs 544");
    if (resize_trail_array(sim, ck_obj_field(obj, "oldSpriteDirection"), TR_CK_KIND_I32,
                           want, slot, 2) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "oldSpriteDirection TrailCacheLength Projectile.cs 544");
    {
        /* SetDefaults zeroes every entry, the tail past the bind cap of 10
         * included. Projectile.cs 600-605 (critters lane). */
        static const char *const names[3] = { "oldPos", "oldRot", "oldSpriteDirection" };
        int a;
        for (a = 0; a < 3; a++) {
            tr_ck_value_t *arr = ck_obj_field(obj, names[a]);
            int32_t i;
            if (!arr || arr->kind != TR_CK_KIND_ARRAY || !arr->u.seq.items)
                continue;
            for (i = 10; i < arr->n; i++) {
                tr_ck_value_t *v = &arr->u.seq.items[i];
                if (v->kind == TR_CK_KIND_VEC2) {
                    v->u.vec2.x = 0.0f;
                    v->u.vec2.y = 0.0f;
                } else if (v->kind == TR_CK_KIND_F32) {
                    v->u.f32 = 0.0f;
                } else if (v->kind == TR_CK_KIND_I32) {
                    v->u.i32 = 0;
                }
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_new_supported_type(int32_t type)
{
    /* AI_008 casters 24/32 spawn spell NPCs, not projectiles.
     * AI_019 Antlion fires Sand Ball (type 31). Projectile.cs 979.
     * AI_004 Vilethorn grows segments through NewProjectile.
     * AI_038 snowmen fire 109 (SnowBallHostile) and 110 (BulletDeadeye).
     * NPC AI_036 Prime Laser fires 100 (DeathLaser). NPC.cs 20251 / 20322.
     * NPC AI_035 Prime Cannon fires 102 (BombSkeletronPrime). NPC.cs 20058.
     * AI_045 rain-cloud children. Projectile.cs 20969, 20977, 54071, 54074.
     * AI_042 Crystal Leaf shot 227. Projectile.cs 20812.
     * AI_046 rainbow rod trail segment 251. Projectile.cs 21046.
     * AI_053 hydra bolts 309, 378, 967.
     * NPC AI_046 Golem head fires 258 (Eye Fire) and 259 (Eye Laser).
     * NPC.cs 22141 / 22187 / 22226 / 22248.
     * NPC AI_048 free Golem head fires Eye Beam (258) and Eye Fire (259).
     * NPC AI_028 Wall of Flesh eye fires 83 (Death Laser). NPC.cs 18039.
     * NPC AI_062 Elf Copter fires 180 (BulletDeadeye). NPC.cs 24505.
     * AI_062 minion shots: Hornet 374, Imp 376, Tempest 408, UFO 433,
     * Stardust Cell 614.
     * AI_057 North Pole spear drops snowflake shards (type 344). Projectile.cs 22007.
     * AI_064 Sharknado / Cthulhunado children. Projectile.cs 22378.
     * AI_065 Sharknado bolt Kill spawns Sharknado (type 384). Projectile.cs 53482.
     * AI_068 molotov Kill fire fragments 400-402. Projectile.cs 53593.
     * AI_073 Tesla Turret fires type 435. NPC.cs 25534.
     * AI_075 Charged Blaster Orb 459 from held type 460, laser 461, and
     * Portal Gun bolt 601. Projectile.cs 47768 / 47735 / 48022.
     * AI_076 Scutlix UseAbility fires laser 606. Mount.cs 2539.
     * AI_078 Xenopopper burst uses SetDefaults(0) then musket ball (14).
     * AI_096 Flow Invader fires Stardust Javelin (type 539). NPC.cs 30655.
     * AI_101 Ancient Doom fires Ancient Doom (type 593). NPC.cs 31229.
     * AI_109 Dark Mage bolt is type 675. NPC.cs 49858.
     * AI_111 Etherian Lightning Bug fires 682 (DD2LightningBugZap).
     * AI_119 Angry Dandelion fires Dandelion Seed (type 836). NPC.cs 35022.
     * NPC AI_051 Plantera fires Seed 275, Poison Seed 276, Thorn Ball 277. NPC.cs 22789.
     * NPC AI_120 Empress of Light spawn-in prism (type 874). NPC.cs 34137.
     * NPC AI_030 Retinazer fires Death Laser (type 83). NPC.cs 18390.
     * NPC AI_031 Spazmatism fires CursedFlameHostile (type 96). NPC.cs 18891.
     * NPC AI_057 Mourning Wood fires GreekFire1 (type 325). NPC.cs 23564.
     * NPC AI_060 Ice Queen fires 348 (ice bolt) and 349 (frost wave).
     * NPC.cs 24101, 24192.
     * NPC AI_061 Santa-NK1 fires 180 (presents), 352 (rockets), 350 (missiles),
     * 351 (upward presents). NPC.cs 24317, 24354, 24376, 24400.
     * NPC AI_075 riders fire 438 (Ray Gunner), 240 (Dutchman cannon),
     * 447/448/449 (Martian Saucer). NPC.cs 25990, 26043, 26090, 26127, 26148.
     * AI_097 Nebula Floater fires NebulaEye (type 574). NPC.cs 30671.
     * AI_102 Sand Elemental fires SandnadoHostile (type 658). NPC.cs 31335.
     * NPC AI_079 Moon Lord head fires Phantasmal Eye (type 462). NPC.cs 27717.
     * AI_130 Flameburst tower shots 664/666/668. Projectile.cs 49189.
     * AI_134 Ballista fires bolt 680. Projectile.cs 49399.
     * AI_138 explosive trap explosions 694, 695, 696. Projectile.cs 49760.
     * AI_148 star spawner fires Falling Star (type 12). Projectile.cs 37443.
     * Player.UpdateBuffs bunny pet re-summon is type 111. Player.cs 9275.
     * NPC AI_003 Stardust Soldier fires StardustSoldierLaser (type 537),
     * ai1 = whoAmI. NPC.cs 45237. */
    /* Type 0 is SetDefaults(0) for an unset Xenopopper localAI[0] burst.
     * Type 1 is Wooden Arrow from Player.ItemCheck_Shoot (bow) and the
     * Guide wooden arrow. NPC.cs 41295 / 41440.
     * Type 14 is the musket-ball ammo Xenopopper fires when localAI[0] is 14,
     * Flintlock Pistol ammo, and the Arms Dealer flintlock shot. NPC.cs 41217.
     * Type 121 is Amethyst Bolt from the Amethyst Staff. */
    if (type == 0 || type == 1 || type == 14 || type == 121)
        return 1;
    /* Gas Trap cloud 1007 (AI_092, ai_style_092.c) from Projectile.GasTrapCheck
     * when a chest holding a Gas Trap opens. Projectile.cs 29139. */
    if (type == 1007)
        return 1;
    /* Spore minion 567/568 (AI_105, ai_style_105.c) from Player.SporeSac.
     * Player.cs 35454. */
    if (type == 567 || type == 568)
        return 1;
    /* Bee hive 655 (AI_025, ai_style_025.c) dropped by WorldGen.ShakeTree on
     * a jungle tree. WorldGen.cs 46026-46028. */
    if (type == 655)
        return 1;
    /* Chlorophyte Orb 228 (AI_044) from Chlorophyte Partisan 222 and North
     * Pole snowflake 343 (AI_057) from spear 342. Projectile.cs 32899 / 32905. */
    if (type == 228 || type == 343)
        return 1;
    /* Mushroom spore 131 (AI_030) from spear 130; Ghastly Glaive shot 732
     * (AI_044) from 730. Projectile.cs 32886 / 32892. */
    if (type == 131 || type == 732)
        return 1;
    /* AI_001 ports: Stynger bolt 246 (Kill spawns 249), Candy Corn 311,
     * Jack 'O Lantern 312, darts 477-479. Projectile.cs 40781-40934. */
    if (type == 246 || type == 311 || type == 312 || type == 477 || type == 478 || type == 479)
        return 1;
    /* Bone Javelin 598 and Daybreak 636 (AI_113), Flying Dragon boom 684 and
     * Electrosphere missile 442 (AI_001) from ItemCheck_Shoot. */
    if (type == 598 || type == 636 || type == 684 || type == 442 || type == 404 || type == 405)
        return 1;
    /* Electrosphere 443 (AI_077) from the 442 Kill (Projectile.cs 53256); Life
     * Crystal Boulder 1014 (AI_025) from a tile 665 placement (9159); Daybreak
     * explosion 953 (AI_117) from the 636 Kill (51851). */
    if (type == 443 || type == 953 || type == 1014)
        return 1;
    /* Dungeon caster shots from NPC AI_008: Ragged / Necromancer shadow beam
     * 290 (AI_048), Diabolist lost soul 293 (AI_051), Rune Wizard rune 129
     * and Ice Elemental-family spit 177 (AI_028). */
    if (type == 290 || type == 293 || type == 129 || type == 177)
        return 1;
    /* NPC AI_003 expert Corite / Giant Corite / Featherfall spit 472
     * (AI_001). NPC.cs 44671-44692. */
    if (type == 472)
        return 1;
    /* Void Lens 734 (AI_154) from its item (ItemCheck_Shoot). */
    if (tr_projectile_style154_supported_type(type))
        return 1;
    /* Last Prism beam 632 (AI_084) from the 633 holdout (Projectile.cs 47852). */
    if (type == 632)
        return 1;
    /* Tiny Eater 307 (AI_036) from the 306 Kill. Projectile.cs 55459. */
    if (type == 307)
        return 1;
    /* Gap probe 9159 (npc-combat lane): held drills / chainsaws / jackhammers
     * (AI_020, every type in ai_style_020.c), yoyos (AI_099) and boomerangs
     * (AI_003) whose AI is already ported. */
    if (tr_projectile_style20_supported_type(type) || tr_projectile_style99_supported_type(type)
        || tr_projectile_style3_supported_type(type)
        /* Golf balls (AI_149), kites (AI_160), fishing bobbers (AI_061). */
        || tr_projectile_style149_supported_type(type)
        || tr_projectile_style160_supported_type(type)
        || tr_projectile_style61_supported_type(type)
        || tr_projectile_style29_supported_type(type)
        /* Rope coils (AI_035) and held channel weapons (AI_075). */
        || tr_projectile_style35_supported_type(type)
        || tr_projectile_style75_supported_type(type)
        /* Sprays (AI_031, 145 is admitted above) and flares (AI_033). */
        || tr_projectile_style31_supported_type(type)
        || tr_projectile_style33_supported_type(type)
        /* Boulders (AI_025, 99/655/1014 are admitted above). */
        || tr_projectile_style25_supported_type(type)
        /* Beams (AI_027, 114/115/116/173 are admitted above). */
        || tr_projectile_style27_supported_type(type)
        /* Spore Sac clouds (AI_105) and spore gas (AI_106). */
        || tr_projectile_style105_supported_type(type)
        || tr_projectile_style106_supported_type(type)
        /* Empress star 728 (AI_151) and Super Star Cannon beam 729 (AI_152). */
        || tr_projectile_style151_supported_type(type)
        || tr_projectile_style152_supported_type(type)
        /* Lantern 918 (AI_178) and Flame sac 995 (AI_192): no Damage,
         * StatusNPC, or Kill arm (Projectile.cs 9427-12400, 50708-57404). */
        || tr_projectile_style178_supported_type(type)
        || tr_projectile_style192_supported_type(type)
        /* Nail 514 (AI_093), First Fractal 857 (AI_168), pellet-storm core
         * 871 (AI_172) and Reaping scythe 916 (AI_176): npc-lane gap
         * probes; Damage / Kill arms reviewed in combat.c. */
        || tr_projectile_style93_supported_type(type)
        || tr_projectile_style168_supported_type(type)
        || tr_projectile_style172_supported_type(type)
        || tr_projectile_style176_supported_type(type)
        /* Flames trap 188 (AI_023), Scutlix crosshair 441 (AI_076),
         * Phantasmal Deathray 455 (AI_084), Stardust Guardian explosion 624
         * (AI_117) and Blood Nautilus tears 813 (AI_108): npc-lane gap
         * probes; their Damage / Kill / StatusNPC arms are reviewed in
         * combat.c and projectile_update.c. */
        || tr_projectile_style23_supported_type(type)
        || tr_projectile_style76_supported_type(type)
        || tr_projectile_style84_supported_type(type)
        || tr_projectile_style117_supported_type(type)
        || tr_projectile_style108_supported_type(type)
        /* Ogre stomp 670 (AI_126) joins the geyser trap 654. */
        || tr_projectile_style126_supported_type(type))
        return 1;
    /* AI_001 batch (npc-combat lane, gap probe 9159). */
    if (type == 88 || type == 248 || type == 302 || type == 323 || type == 389 || type == 484
        || type == 592)
        return 1;
    /* aiStyle 0 (no AI body, no SetDefaults branch: Phasic Warp Ejector/Disc,
     * Storm Tiger attack, Fairy Queen Hymn, Stardust Punch) and aiStyle 1
     * (Bone Glove skull 532, Moon Lord bullet/arrows 638-640, Sky Dragon's
     * Fury shot 709, Volatile Gelatin Ball 937) — npc lane gap probes. */
    if (type == 457 || type == 458 || type == 832 || type == 924 || type == 925
        || type == 532 || type == 638 || type == 639 || type == 640 || type == 709
        || type == 937)
        return 1;
    /* AI_014 thrown family (npc-combat lane, gap probe 9159). */
    if (type == 53 || type == 185 || type == 196 || type == 450 || type == 480 || type == 515
        || type == 928)
        return 1;
    /* AI_016 explosives family (npc-combat lane, gap probe 9159). */
    if (type == 75 || type == 303 || (type >= 776 && type <= 801) || (type >= 803 && type <= 810)
        || type == 862 || type == 863 || (type >= 903 && type <= 906) || type == 910
        || type == 911 || type == 1002)
        return 1;
    /* AI_002 thrown family (npc-combat lane, gap probe 9159): ai_style_002.c
     * ports their AI; Kill arms that are not ported stay fail-closed there. */
    if (type == 21 || type == 54 || type == 93 || type == 249 || type == 300 || type == 306
        || type == 318 || type == 330 || type == 370 || type == 371 || type == 471
        || type == 497 || type == 504 || type == 510 || type == 520 || type == 583
        || type == 589 || type == 599 || type == 621 || type == 69 || type == 70
        || type == 868 || type == 869 || type == 909 || type == 936 || type == 954
        || type == 979 || type == 996 || type == 1012 || type == 861)
        return 1;
    /* Gigazapper zap 437 (AI_001). NPC.cs 44847. */
    if (type == 437)
        return 1;
    /* Scutlix laser 606 (AI_001) from Mount.UseAbility. Mount.cs 2539. */
    if (type == 606)
        return 1;
    /* Flying Knife 491 (AI_009 Old) from item 3030. Item.cs 31470-31476. */
    if (type == 491)
        return 1;
    /* Magnet Sphere 254 (AI_047) from item 1266. */
    if (type == 254)
        return 1;
    /* Magnet Sphere beam 255 (AI_048, ai_style_048.c), shot by 254. */
    if (type == 255)
        return 1;
    /* Medusa Head 535 (AI_100) from item 3269, and its rays 536 (AI_101). */
    if (type == 535 || type == 536)
        return 1;
    /* Counterweights 556-561 (AI_099_1) from Player.Counterweight. Player.cs 10127. */
    if (type >= 556 && type <= 561)
        return 1;
    /* Santank rocket 930 (AI_016) from Mount.UseAbility. Mount.cs 2550. */
    if (type == 930)
        return 1;
    /* Explosive Bunny 281 (AI_049) from WorldGen.ShootFromCannon (Bunny
     * Cannon, Wiring); fixture h2-bunny-cannon. */
    if (type == 281)
        return 1;
    /* Chum 820 (AI_163) from Chum Bucket 4608; fixture ux-chum. */
    if (type == 820)
        return 1;
    /* Classic AI_001 ammo (npc-combat lane): Unholy 4, Jester's 5, Green Laser 20,
     * Meteor Shot 36, Seed 51, Bone Arrow 117, Frostburn Arrow 172. */
    if (type == 4 || type == 5 || type == 20 || type == 36 || type == 51 || type == 117
        || type == 172 || type == 41)
        return 1;
    /* Merchant Bone Arrow 474, Javelin 507, Silver Bullet 981, Bee Arrow 469,
     * Hellwing 485, Shimmer Arrow 1006 (AI_001). */
    if (type == 474 || type == 507 || type == 981 || type == 469 || type == 485
        || type == 1006)
        return 1;
    /* Hardmode AI_001 ammo: Cursed 103/104, Frost Arrow 120, Ichor 278/279,
     * Venom 282/283, Party Bullet 284, Golden Bullet 287, Shadowflame 495. */
    if (type == 103 || type == 104 || type == 120 || type == 278 || type == 279
        || type == 282 || type == 283 || type == 284 || type == 287 || type == 495
        /* Holy Arrow 91 and its star 92 (AI_005). */
        || type == 91 || type == 92
        /* Crystal Bullet 89 and its shards 90 (AI_024). */
        || type == 89 || type == 90
        /* Chlorophyte Bullet 207, Chlorophyte Arrow 225, Nano Bullet 285. */
        || type == 207 || type == 225 || type == 285
        /* Exploding Bullet 286, Book of Skulls skull 837, Geode 772. */
        || type == 286 || type == 837 || type == 772
        /* Skeletron skull 270 (expert AI_011 shots); Clothier's curse 585 (town
         * NPC attack); Spectre Heal 298 and Spectre
         * Wrath 356 from ghostHeal / ghostHurt (Projectile.cs 9890-9966). */
        || type == 270 || type == 585 || type == 298 || type == 356
        /* Player-lane shoot fixtures: 6, 126, 273, 50, 954. */
        || type == 6 || type == 126 || type == 273 || type == 50 || type == 954
        /* Demon Scythe 45 (AI_018) and Ice Block 80 (AI_022). */
        || type == 45 || type == 80
        /* Player-lane shoot fixtures (15690091). */
        || type == 22 || type == 27 || (type >= 122 && type <= 125) || type == 52 || type == 33
        || (type >= 542 && type <= 555) || type == 272 || type == 274 || type == 95
        /* Coin Gun coins 158-161. */
        || (type >= 158 && type <= 161))
        return 1;
    /* Smolstar 864 (AI_169) from Blade Staff 4758; fixture ux-bladestaff. */
    if (type == 864)
        return 1;
    /* Thrown explosives (AI_016) from their items; fixtures ex-* (npc-combat lane). */
    if (type == 28 || type == 29 || type == 37 || type == 397 || type == 470 || type == 516
        || type == 517 || type == 519 || type == 588 || type == 637 || type == 773
        || (type >= 133 && type <= 144) || (type >= 338 && type <= 341))
        return 1;
    /* MinecartMechLaser 591 (AI_101) from Player.CastSuperCartLaser. Mount.cs 3971. */
    if (tr_projectile_style101_supported_type(type))
        return 1;
    /* Pygmy Spear 195 (AI_001) thrown by AI_026 pygmies. Projectile.cs 44101. */
    if (type == 195)
        return 1;
    /* Moon Lord death drama spark 622 (AI_001). NPC.cs 26900 (critters lane). */
    if (type == 622)
        return 1;
    /* Chum 820 (AI_163) from the Chum Bucket, ux-chum (critters lane). */
    if (type == 820)
        return 1;
    /* Spears 47/49 (AI_019), Wooden Yoyo 541 (AI_099), kites 766/767
     * (AI_160) from the default ItemCheck_Shoot arm: hv-spear-277/280,
     * hv-yoyo-3278, hv-kite-4367/4368 run clean through use and Kill. */
    if (type == 47 || type == 49 || type == 541 || type == 766 || type == 767)
        return 1;
    /* Dart trap (Wiring.HitWireSingle 137, Wiring.cs:1697): PoisonDartTrap. */
    if (type == 98)
        return 1;
    /* Super dart trap (Wiring.HitWireSingle case -9, Wiring.cs 1634-1644):
     * PoisonDartTrap 184. AI_001 and the 184/195 Kill dust arm are ported. */
    if (type == 184)
        return 1;
    /* Venom dart trap (Wiring.HitWireSingle tile 137, frameY row 5,
     * Wiring.cs 1529-1536): VenomDartTrap 980. AI_001 trap arm, StatusNPC
     * 9750 and the Kill dust arm at 53890's 98/980 dispatch are ported. */
    if (type == 980)
        return 1;
    /* Stardust Guardian (Player.SetBonus step 7, Player.cs 13753-13759):
     * AI_120 minion, StatusNPC/Kill arms ported. */
    if (type == 623)
        return 1;
    if (type == 12)
        return 1;
    /* Star Cloak / Bee Cloak / Star Veil stars from Player.Hurt
     * (Player.cs:31861), Mana Cloak 723 (its extra dust is ported in
     * ai_style_005.c), and 955 (aiStyle 5). */
    if (type == 723 || type == 724 || type == 725 || type == 726 || type == 955)
        return 1;
    /* AI_001 hostile shots: Goblin Archer arrow 81 and Greek Skeleton
     * javelin 508 (NPC.cs 45093-45137), flaming arrow 82, Spiked Ice Slime
     * spike 174 (NPC.cs 46011). */
    if (type == 38 || type == 44 || type == 110 || type == 180 || type == 240 || type == 594 || type == 681 || type == 682 || type == 672 || type == 673 || type == 674 || type == 713 || type == 662 || type == 671 || type == 675 || type == 676 || type == 683 || type == 685 || type == 686 || type == 687 || type == 326 || type == 327 || type == 328 || type == 329 || type == 345 || type == 346 || type == 347 || type == 1001
        /* Wired devices (Wiring.cs): cannon 162, snowball launcher 166,
         * firework launchers 167-170 and 415-418, fountains 419-422,
         * confetti 733. */
        || type == 162 || type == 166 || (type >= 167 && type <= 170)
        || (type >= 415 && type <= 422) || type == 733
        /* Gun and dart ammo: 242 high velocity, 265 / 355 darts. */
        || type == 242 || type == 265 || type == 355 || type == 336 || type == 337 || type == 819 || (type >= 424 && type <= 426) || type == 645 || type == 189 || type == 316 || type == 444 || type == 304 || type == 305 || type == 94 || type == 496 || type == 851 || type == 951 || type == 190 || type == 972 || (type >= 982 && type <= 984) || type == 997 || type == 321 || type == 973 || type == 985 || type == 308 || type == 377 || type == 966 || type == 378 || type == 379 || type == 611 || type == 615 || type == 630 || type == 705 || type == 714 || type == 927
        /* Remaining hv-shoot projectiles whose AI styles are ported. */
        || type == 9 || type == 237 || type == 243 || type == 482 || type == 976 || type == 754 || type == 756 || type == 831 || type == 970 || type == 856 || type == 931 || type == 932 || type == 933 || type == 476 || type == 974 || type == 85 || type == 1020 || type == 587 || type == 968 || type == 612 || type == 503 || type == 660 || type == 641 || type == 643 || type == 642 || type == 644 || (type >= 833 && type <= 835) || type == 818 || type == 963 || type == 108 || type == 99 || type == 164 || type == 654 || type == 600 || type == 498 || type == 501 || type == 81 || type == 82 || type == 174 || type == 176
        || type == 257 || type == 508
        /* Reopened endgame styles: Bubble Gun 410 (AI_072), Toxic Flask 523
         * (AI_095), Kraken 534 (AI_099). */
        || type == 410 || type == 523 || type == 534
        /* Vortex Beater rocket 616 (AI_001). */
        || type == 616 || type == 706 || type == 661 || type == 634 || type == 635 || type == 710
        || type == 711
        /* Celebration Mk2 rockets 715-718 (AI_147). */
        || (type >= 715 && type <= 718)
        /* Phantasm arrow 631 (AI_122) from Damage phantasmTime (11291). */
        || type == 631
        /* Portal gun bolt 601 (AI_001). */
        || type == 601 || type == 602
        /* Sky Dragon's Fury 707 and Sleepy Octopod 697 (AI_140), its ground
         * explosion 698 (AI_141). */
        || type == 707 || type == 697 || type == 698
        /* Ghastly Glaive 699 (AI_142) and its ghast 700 (AI_143). Sky
         * Dragon's Fury T3 708 shares AI_142's held arm (Projectile.cs
         * 50168-50240). */
        || type == 699 || type == 700 || type == 708
        /* Dreadnautilus blood shot 814 (AI_001). */
        || type == 814 || type == 811
        /* Magic missiles 16, 34, 79 (AI_009). */
        || type == 16 || type == 34 || type == 79)
        return 1;
    /* WorldGen.UpdateWorld_Inner falling star spawner (type 720).
     * WorldGen.cs 53120. */
    if (type == 720)
        return 1;
    /* Bunny pet re-summon from UpdateBuffs buffType 40. Player.cs 9275. */
    if (type == 111)
        return 1;
    /* Drill mount crosshair 453 (AI_076) from Mount.UseAbility type 8
     * (Mount.cs 2577-2595, ItemCheck_HandleMount). pf-ride-drill. */
    if (type == 453)
        return 1;
    /* Pets from ItemCheck_Shoot (Player.cs:40476) and their pet buffs. */
    /* Player.TorchAttack fires the Torch God flame 949 (AI_184). Player.cs:15295. */
    if (tr_projectile_style184_supported_type(type))
        return 1;
    if (tr_projectile_style26_supported_type(type))
        return 1;
    if (tr_projectile_style67_supported_type(type))
        return 1;
    if (tr_projectile_style144_supported_type(type))
        return 1;
    if (tr_projectile_style62_supported_type(type))
        return 1;
    if (tr_projectile_style156_supported_type(type))
        return 1;
    /* Stardust Dragon segments 625-628 from ItemCheck_Shoot (Player.cs 40427-40471). */
    if (tr_projectile_style121_supported_type(type))
        return 1;
    /* DD2 sentries from ItemCheck_Shoot (Player.cs 40819-40855): flameburst
     * 663/665/667, ballista 677-679, lightning aura 688-690, explosive trap
     * 691-693. */
    if (tr_projectile_style130_supported_type(type) || tr_projectile_style134_supported_type(type)
        || tr_projectile_style137_supported_type(type) || tr_projectile_style138_supported_type(type))
        return 1;
    /* Flails (15), spears (19), whips (165): ItemCheck_Shoot default arm. */
    if (tr_projectile_style15_supported_type(type) || tr_projectile_style19_supported_type(type)
        || tr_projectile_style165_supported_type(type))
        return 1;
    if (type == 31 || type == 83 || type == 96 || type == 109 || type == 110 || type == 180 || type == 227
        || type == 238 || type == 239 || type == 240 || type == 244 || type == 245 || type == 251
        || type == 264 || type == 309 || type == 325 || type == 344 || type == 348 || type == 349 || type == 350 || type == 351 || type == 352 || type == 374 || type == 376
        || type == 275 || type == 276 || type == 277
        || type == 258 || type == 259
        || type == 920 || type == 921 || type == 922 || type == 926
        /* Slime spike 605 (NPC 535, NPC.cs 46041/46058; npc-combat lane) and
         * rolling cactus spike 763 (Projectile.cs 14860). */
        || type == 605 || type == 763
        || type == 872 || type == 873 || type == 919 || type == 923
        || type == 464 || type == 465 || type == 467 || type == 468 || type == 490
        || type == 466 || type == 580 || type == 526 || type == 573 || type == 575 || type == 576 || type == 578 || type == 579 || type == 577 || type == 581 || type == 540 || type == 629 || type == 538 || type == 452 || type == 454 || type == 456
        || type == 100
        || type == 102
        || type == 378
        || type == 384 || type == 400 || type == 401 || type == 402
        || type == 408 || type == 433 || type == 435 || type == 436 || type == 438 || type == 447 || type == 448 || type == 449 || type == 459 || type == 461 || type == 537 || type == 539 || type == 574
        || type == 601
        || type == 462
        || type == 593
        || type == 606
        || type == 614 || type == 658
        || type == 664 || type == 666 || type == 668
        || type == 675 || type == 680 || type == 682 || type == 694
        || type == 695 || type == 696 || type == 836 || type == 967
        || type == 874)
        return 1;
    /* Player melee-hit residues: ApplyNPCOnHitEffects / OnHit projectiles.
     * 181/566 bees, 221 petal, 289 flask confetti, 524 hive, 908 titanium,
     * 971 tentacle, 975 blood butcherer, 977 muramasa, 978 volcano. */
    if (type == 181 || type == 221 || type == 289 || type == 524 || type == 566
        || type == 908 || type == 971 || type == 975 || type == 977
        || type == 978)
        return 1;
    /* Player.QuickGrapple hooks (AI_007). Player.cs 4602-4610 (player-full). */
    if (tr_projectile_style7_supported_type(type))
        return 1;
    /* Player.DashMovement solar hit. Player.cs 17886. Type 608 SolarWhipSwordExplosion. */
    if (type == 608)
        return 1;
    /* The Grand Design's wire kite (aiStyle 125, ai_style_125.c). */
    if (type == 651)
        return 1;
    /* Light pets from their buffs (player lane fixtures pf-pet-19/152/190):
     * Shadow Orb 18 (AI_011), Magic Lantern 492 (AI_090), 650 (AI_124). */
    if (type == 18 || type == 492 || type == 650
        /* Fairy light pets 72, 86, 87 (AI_011; buffs 27, 101, 102). */
        || type == 72 || type == 86 || type == 87
        /* Crystal Leaf 226 (AI_042; Chlorophyte set buff 60). */
        || type == 226)
        return 1;
    /* Golf club helper (aiStyle 150, ai_style_150.c). */
    if (tr_projectile_style150_supported_type(type))
        return 1;
    /* Golf balls 721 and 739-752 (aiStyle 149, one SetDefaults arm,
     * Projectile.cs 7102) from ItemCheck_Shoot Player.cs:39654 (player-full). */
    if (tr_projectile_style149_supported_type(type))
        return 1;
    /* Hammush 787 spores (aiStyle 30, ai_style_030.c) from
     * ItemCheck_EmitHammushProjectiles Player.cs:37189 (player-full). */
    if (type == 131)
        return 1;
    if (tr_projectile_style50_supported_type(type))
        return 1;
    if (tr_projectile_style64_supported_type(type))
        return 1;
    /* NPC AI_069 Duke Fishron fires SharknadoBolt (type 385). NPC.cs 36905 / 37097. */
    if (tr_projectile_style65_supported_type(type))
        return 1;
    /* Grave markers from Player.DropTombstone Player.cs:32261. */
    if (tr_projectile_style17_supported_type(type))
        return 1;
    /* Falling-tile projectiles from WorldGen.SpawnFallingBlockProjectile.
     * Sand 31 is also in the list above; silt 71, slush 179, pearlsand 67
     * come through style 10. Overlap with ai_style_010.c. */
    if (tr_projectile_style10_supported_type(type))
        return 1;
    /* tape-e3 copper shortsword 3507 fires CopperShortswordStab (938). */
    if (tr_projectile_style161_supported_type(type))
        return 1;
    /* player-item-shoot-residues spawned types. Named rows only: do not
     * pull in style1/2/5/21 helpers (style5 would open Starfury star 9). */
    if (type == 2) /* moltenQuiver wooden-arrow remap. Player.cs 43994. */
        return 1;
    if (type == 3) /* Shuriken. Player.cs 39260. */
        return 1;
    if (type == 76 || type == 77 || type == 78) /* Magical Harp notes. Player.cs 39549. */
        return 1;
    if (type == 42 || type == 51 || type == 65 || type == 68 || type == 93
        || type == 117 || type == 120 || type == 133 || type == 134
        || type == 145 || type == 242 || type == 354 || type == 357
        || type == 359 || type == 360 || type == 439 || type == 469
        || type == 485 || type == 495 || type == 507 || type == 659
        || type == 704)
        return 1;
    /* Hostile pre-hardmode shots (critters lane): hornet stinger 55. */
    /* Queen Bee stinger 719. NPC.cs 21705 (critters lane). */
    /* Deerclops ice spike 961 (AI_157). NPC.cs 32816 (critters lane). */
    /* Deerclops shadow hand 965 (AI_187). NPC.cs 32638 (critters lane). */
    /* Deerclops rubble 962 (AI_001). NPC.cs 32706 (critters lane). */
    /* Ichor Sticker Golden Shower stream 288 (AI_012). NPC.cs 17043. */
    if (type == 55 || type == 572 || type == 719 || type == 961 || type == 965 || type == 962 || type == 84
        || type == 288
        /* Spazmatism Eye Fire 101 (AI_023). NPC.cs 19143 (critters lane). */
        || type == 101
        /* Ice Elemental Frost Blast 128 (AI_028). NPC.cs 16997 (critters lane). */
        || type == 128
        /* Red Devil Unholy Trident 115 (AI_027). NPC.cs 15663 (critters lane). */
        || type == 115
        /* Desert Spirit curse orb 596 (AI_107). NPC.cs 14023 (critters lane). */
        || type == 596
        /* Sandnado 657 from the Sand Elemental's 658 (AI_128). Projectile.cs 28370. */
        || type == 657
        /* Lihzahrd power sphere 656 (AI_127). Projectile.cs 28206. */
        || type == 656
        /* Giant Cursed Skull bolt 299 (AI_001). NPC.cs 14465 (critters lane). */
        || type == 299)
        return 1;
    /* Coin portal from SpawnThingsFromPot (WorldGen.cs 41140). */
    if (type == 518)
        return 1;
    /* Town NPC AI_007 shots. NPC.cs 41016-41635. */
    if (type == 15 || type == 21 || type == 24 || type == 30 || type == 48
        || type == 135 || type == 162 || type == 267 || type == 520
        || type == 582 || type == 583 || type == 584 || type == 585
        || type == 586 || type == 587 || type == 588 || type == 589
        || type == 590 || type == 669 || type == 721 || type == 880
        || type == 929 || type == 950)
        return 1;
    /* Probe-3 water shots (npc-combat lane): each type is listed in the
     * supported-type table of its ported AI style. Kill, tile-collide and
     * damage arms that are not ported stay fail-closed downstream. */
    if (type == 604 || type == 603 || type == 388 || (type >= 511 && type <= 513) || type == 712 || type == 358 || type == 406 || type == 10 || type == 463 || type == 1019 || type == 502 || type == 261 || type == 907 || type == 335 || type == 440 || type == 451 || type == 525 || type == 617 || type == 618 || type == 473 || type == 876 || type == 178 || type == 11 || type == 23 || type == 114 || type == 116
        || type == 118 || type == 119
        || type == 155 || type == 173 || type == 183 || type == 206 || type == 229
        || type == 250 || type == 253 || type == 260 || type == 262 || type == 263
        || type == 271 || type == 280 || type == 294 || type == 297 || type == 317
        || type == 387 || type == 399 || type == 409 || type == 481 || type == 483
        || type == 533 || type == 759 || type == 761 || type == 762 || type == 855
        || type == 882 || type == 883 || type == 887 || type == 888 || type == 893
        || type == 895 || type == 896 || type == 898 || type == 957 || type == 969
        /* Cool Whip snowflake 917 (AI_177) from the 912 hit (Projectile.cs 11314). */
        || type == 917
        /* Fairy Glowstick 870 (AI_014 then AI_170, ai_style_170.c). */
        || type == 870
        /* Trap blade 186 (AI_037), flame trap 187 (AI_038), Magical Harp
         * 434 (AI_074), Ancient Doom 565 (AI_104), Solar Eruption pillar
         * 607 (AI_116), Deerclops shadow hand 964 (AI_187). */
        || tr_projectile_style37_supported_type(type)
        || tr_projectile_style38_supported_type(type)
        || tr_projectile_style74_supported_type(type)
        || tr_projectile_style104_supported_type(type)
        || tr_projectile_style116_supported_type(type)
        /* Boss summon portal 490 (AI_089). Projectile.cs 24749. */
        || tr_projectile_style089_supported_type(type)
        || tr_projectile_style187_supported_type(type))
        return 1;
    return tr_projectile_style4_supported_type(type);
}

static int32_t i32_sat(int64_t v)
{
    if (v > 2147483647LL)
        return 2147483647;
    if (v < (-2147483647LL - 1))
        return (int32_t)(-2147483647LL - 1);
    return (int32_t)v;
}

static uint8_t u8_from_i64(int64_t v)
{
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return (uint8_t)v;
}

static int apply_set_defaults(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int32_t type)
{
    uint32_t i;
    uint32_t n;

    if (!tr_projectile_defaults_contains(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SetDefaults type=%d Projectile.cs 9159",
                                (int)type);

    memset(proj, 0, sizeof(*proj));
    proj->active = tr_projectile_defaults_active(type) ? 1u : 0u;
    proj->direction = i32_sat(tr_projectile_defaults_direction(type));
    proj->entity_id = tr_projectile_defaults_entityId(type);
    proj->height = i32_sat(tr_projectile_defaults_height(type));
    proj->honey_wet = tr_projectile_defaults_honeyWet(type) ? 1u : 0u;
    proj->lava_wet = tr_projectile_defaults_lavaWet(type) ? 1u : 0u;
    proj->old_direction = i32_sat(tr_projectile_defaults_oldDirection(type));
    proj->old_position.x = tr_projectile_defaults_oldPosition_x(type);
    proj->old_position.y = tr_projectile_defaults_oldPosition_y(type);
    proj->old_velocity.x = tr_projectile_defaults_oldVelocity_x(type);
    proj->old_velocity.y = tr_projectile_defaults_oldVelocity_y(type);
    proj->position.x = tr_projectile_defaults_position_x(type);
    proj->position.y = tr_projectile_defaults_position_y(type);
    proj->shimmer_wet = tr_projectile_defaults_shimmerWet(type) ? 1u : 0u;
    proj->velocity.x = tr_projectile_defaults_velocity_x(type);
    proj->velocity.y = tr_projectile_defaults_velocity_y(type);
    proj->wet = tr_projectile_defaults_wet(type) ? 1u : 0u;
    proj->wet_count = u8_from_i64(tr_projectile_defaults_wetCount(type));
    proj->who_am_i = i32_sat(tr_projectile_defaults_whoAmI(type));
    proj->width = i32_sat(tr_projectile_defaults_width(type));
    proj->whip_points_for_collision =
        i32_sat(tr_projectile_defaults_WhipPointsForCollision_count(type));
    /* WhipSettings comes from the generated per-type defaults table, which
     * bakes in VanillaWhipSettings Projectile.cs 34430-34467 (via
     * DefaultToWhip, 9089-9105). */
    proj->whip_settings.range_multiplier =
        tr_projectile_defaults_WhipSettings_RangeMultiplier(type);
    proj->whip_settings.segments =
        i32_sat(tr_projectile_defaults_WhipSettings_Segments(type));
    proj->armor_penetration = i32_sat(tr_projectile_defaults__armorPenetration(type));
    proj->crit = i32_sat(tr_projectile_defaults__crit(type));
    proj->ai_style = i32_sat(tr_projectile_defaults_aiStyle(type));
    proj->alpha = i32_sat(tr_projectile_defaults_alpha(type));
    proj->applies_immunity_time_on_single_hits =
        tr_projectile_defaults_appliesImmunityTimeOnSingleHits(type) ? 1u : 0u;
    proj->arrow = tr_projectile_defaults_arrow(type) ? 1u : 0u;
    proj->banner_id_to_respond_to =
        i32_sat(tr_projectile_defaults_bannerIdToRespondTo(type));
    proj->bobber = tr_projectile_defaults_bobber(type) ? 1u : 0u;
    proj->cold_damage = tr_projectile_defaults_coldDamage(type) ? 1u : 0u;
    proj->counterweight = tr_projectile_defaults_counterweight(type) ? 1u : 0u;
    proj->damage = i32_sat(tr_projectile_defaults_damage(type));
    proj->decides_manual_fall_through =
        tr_projectile_defaults_decidesManualFallThrough(type) ? 1u : 0u;
    proj->extra_updates = i32_sat(tr_projectile_defaults_extraUpdates(type));
    proj->frame = i32_sat(tr_projectile_defaults_frame(type));
    proj->frame_counter = i32_sat(tr_projectile_defaults_frameCounter(type));
    proj->friendly = tr_projectile_defaults_friendly(type) ? 1u : 0u;
    proj->gfx_off_y = tr_projectile_defaults_gfxOffY(type);
    proj->glow_mask = (int16_t)i32_sat(tr_projectile_defaults_glowMask(type));
    proj->hide = tr_projectile_defaults_hide(type) ? 1u : 0u;
    proj->hostile = tr_projectile_defaults_hostile(type) ? 1u : 0u;
    proj->id_static_npc_hit_cooldown =
        i32_sat(tr_projectile_defaults_idStaticNPCHitCooldown(type));
    proj->identity = i32_sat(tr_projectile_defaults_identity(type));
    proj->ignore_water = tr_projectile_defaults_ignoreWater(type) ? 1u : 0u;
    proj->is_a_preview_dummy = tr_projectile_defaults_isAPreviewDummy(type) ? 1u : 0u;
    proj->knock_back = tr_projectile_defaults_knockBack(type);
    proj->light = tr_projectile_defaults_light(type);
    proj->local_npc_hit_cooldown =
        i32_sat(tr_projectile_defaults_localNPCHitCooldown(type));
    proj->manual_direction_change =
        tr_projectile_defaults_manualDirectionChange(type) ? 1u : 0u;
    proj->max_penetrate = i32_sat(tr_projectile_defaults_maxPenetrate(type));
    proj->minion = tr_projectile_defaults_minion(type) ? 1u : 0u;
    proj->minion_pos = i32_sat(tr_projectile_defaults_minionPos(type));
    proj->minion_slots = tr_projectile_defaults_minionSlots(type);
    proj->net_important = tr_projectile_defaults_netImportant(type) ? 1u : 0u;
    proj->net_spam = i32_sat(tr_projectile_defaults_netSpam(type));
    proj->net_update = tr_projectile_defaults_netUpdate(type) ? 1u : 0u;
    proj->net_update2 = tr_projectile_defaults_netUpdate2(type) ? 1u : 0u;
    proj->no_drop_item = tr_projectile_defaults_noDropItem(type) ? 1u : 0u;
    proj->no_enchantment_visuals =
        tr_projectile_defaults_noEnchantmentVisuals(type) ? 1u : 0u;
    proj->no_enchantments = tr_projectile_defaults_noEnchantments(type) ? 1u : 0u;
    proj->npc_proj = tr_projectile_defaults_npcProj(type) ? 1u : 0u;
    proj->num_hits = i32_sat(tr_projectile_defaults_numHits(type));
    proj->num_updates = i32_sat(tr_projectile_defaults_numUpdates(type));
    proj->original_damage = i32_sat(tr_projectile_defaults_originalDamage(type));
    proj->originated_from_activable_tile =
        tr_projectile_defaults_originatedFromActivableTile(type) ? 1u : 0u;
    proj->owner = i32_sat(tr_projectile_defaults_owner(type));
    proj->owner_hit_check = tr_projectile_defaults_ownerHitCheck(type) ? 1u : 0u;
    proj->owner_hit_check_distance =
        tr_projectile_defaults_ownerHitCheckDistance(type);
    proj->penetrate = i32_sat(tr_projectile_defaults_penetrate(type));
    proj->proj_u_uid = i32_sat(tr_projectile_defaults_projUUID(type));
    proj->reflected = tr_projectile_defaults_reflected(type) ? 1u : 0u;
    proj->restrike_delay = i32_sat(tr_projectile_defaults_restrikeDelay(type));
    proj->rotation = tr_projectile_defaults_rotation(type);
    proj->scale = tr_projectile_defaults_scale(type);
    /* SetDefaults rolls scale, then SetDefaults_End multiplies width/height.
     * Projectile.cs 2883 / 8629 / 9071. Body size is 20 for 221 and 977. */
    if (type == 1001) {
        /* Headless Horseman pumpkin. Projectile.cs 8901-8910, then
         * SetDefaults_End (9071-9072) scales the 26x26 body. */
        proj->scale = 1.0f + (float)tr_rng_next_max(&sim->main_rand, 51, 8908u) * 0.01f;
        proj->width = (int32_t)(26.0f * proj->scale);
        proj->height = (int32_t)(26.0f * proj->scale);
    }
    if (type == 221 || type == 977 || type == 976) {
        /* 976: Projectile.cs 8688. */
        uint32_t site = (type == 221) ? 2883u : type == 976 ? 8688u : 8629u;
        proj->scale = 1.0f
            + (float)tr_rng_next_max(&sim->main_rand, 30, site) * 0.01f;
        proj->width = (int32_t)(20.0f * proj->scale);
        proj->height = (int32_t)(20.0f * proj->scale);
    }
    proj->sentry = tr_projectile_defaults_sentry(type) ? 1u : 0u;
    proj->should_fall_through =
        tr_projectile_defaults_shouldFallThrough(type) ? 1u : 0u;
    proj->sound_delay = i32_sat(tr_projectile_defaults_soundDelay(type));
    proj->sprite_direction = i32_sat(tr_projectile_defaults_spriteDirection(type));
    proj->step_speed = tr_projectile_defaults_stepSpeed(type);
    proj->stops_dealing_damage_after_penetrate_hits =
        tr_projectile_defaults_stopsDealingDamageAfterPenetrateHits(type) ? 1u : 0u;
    proj->tile_collide = tr_projectile_defaults_tileCollide(type) ? 1u : 0u;
    proj->time_left = i32_sat(tr_projectile_defaults_timeLeft(type));
    proj->trap = tr_projectile_defaults_trap(type) ? 1u : 0u;
    proj->type = i32_sat(tr_projectile_defaults_type(type));
    proj->uses_id_static_npc_immunity =
        tr_projectile_defaults_usesIDStaticNPCImmunity(type) ? 1u : 0u;
    proj->uses_local_npc_immunity =
        tr_projectile_defaults_usesLocalNPCImmunity(type) ? 1u : 0u;
    proj->uses_owner_melee_hit_cd =
        tr_projectile_defaults_usesOwnerMeleeHitCD(type) ? 1u : 0u;

    n = (uint32_t)tr_projectile_defaults_ai_count(type);
    if (n > 3)
        n = 3;
    for (i = 0; i < n; i++)
        proj->ai[i] = tr_projectile_defaults_ai_at(type, (int32_t)i);
    n = (uint32_t)tr_projectile_defaults_localAI_count(type);
    if (n > 3)
        n = 3;
    for (i = 0; i < n; i++)
        proj->local_ai[i] = tr_projectile_defaults_localAI_at(type, (int32_t)i);
    n = (uint32_t)tr_projectile_defaults_localNPCImmunity_count(type);
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++)
        proj->local_npc_immunity[i] =
            i32_sat(tr_projectile_defaults_localNPCImmunity_at(type, (int32_t)i));
    n = (uint32_t)tr_projectile_defaults_oldPos_count(type);
    if (n > 10)
        n = 10;
    for (i = 0; i < n; i++) {
        proj->old_pos[i].x = tr_projectile_defaults_oldPos_x(type, (int32_t)i);
        proj->old_pos[i].y = tr_projectile_defaults_oldPos_y(type, (int32_t)i);
    }
    n = (uint32_t)tr_projectile_defaults_oldRot_count(type);
    if (n > 10)
        n = 10;
    for (i = 0; i < n; i++)
        proj->old_rot[i] = tr_projectile_defaults_oldRot_at(type, (int32_t)i);
    n = (uint32_t)tr_projectile_defaults_oldSpriteDirection_count(type);
    if (n > 10)
        n = 10;
    for (i = 0; i < n; i++)
        proj->old_sprite_direction[i] =
            i32_sat(tr_projectile_defaults_oldSpriteDirection_at(type, (int32_t)i));
    n = (uint32_t)tr_projectile_defaults_playerImmune_count(type);
    if (n > 255)
        n = 255;
    for (i = 0; i < n; i++)
        proj->player_immune[i] =
            i32_sat(tr_projectile_defaults_playerImmune_at(type, (int32_t)i));

    if (tr_tick_sim_intern(sim, "", 0, &proj->misc_text) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "SetDefaults miscText intern Projectile.cs 9159");
    /* SetDefaults leaves nameOverride at the constructor null. Projectile.cs 630-670. */
    proj->name_override = -1;
    if (proj >= sim->projectiles && proj < sim->projectiles + TR_TICK_SIM_PROJECTILE_CAP) {
        /* DamageType from SetDefaults; ApplyStatsFromSource starts the
         * Original stats from the defaults (Projectile.TML.cs 121-123). */
        size_t k = (size_t)(proj - sim->projectiles);
        sim->proj_damage_class[k] = (int8_t)tr_projectile_defaults__damageClass_type_id(type);
        sim->proj_original_crit[k] = proj->crit;
        sim->proj_original_armor_pen[k] = proj->armor_penetration;
    }
    return TR_TICK_OK;
}

int tr_projectile_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                      int32_t type, int32_t damage, float knock_back,
                      int32_t owner, float ai0, float ai1, float ai2,
                      int32_t *out_slot)
{
    int32_t i;
    int32_t num;
    int32_t n;
    tr_tick_projectile_t *proj;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int wet;
    int rc;

    if (!sim || !out_slot)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "NewProjectile has no sim");
    if (owner == -1)
        owner = sim->world.my_player;
#ifdef TR_SHOOT_GATE_PROBE
    /* Gate probe build (scripts/shoot-probe.sh): spawn any type, name the
     * ones the allow-list refuses. */
    if (!tr_projectile_new_supported_type(type))
        fprintf(stderr, "NEWPROJ-PROBE type=%d\n", (int)type);
#else
    if (!tr_projectile_new_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NewProjectile type=%d Projectile.cs 9159",
                                (int)type);
#endif

    /* Projectile.cs 9164-9173. Scan the 1000 live slots even when the
     * checkpoint prefix count is 0 (inactive slots stay zeroed). tape-e3
     * shortsword spawn was landing on dummy slot 1000 and never Updating. */
    n = 1000;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    num = 1000;
    for (i = 0; i < n; i++) {
        if (!sim->projectiles[i].active) {
            num = i;
            break;
        }
    }
    if (num == 1000 && TR_TICK_SIM_PROJECTILE_CAP < 1001)
        /* Main.projectile has free slots past this sim's (TR_SLIM_CAPS). */
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED more than %d live projectiles", (int)TR_TICK_SIM_PROJECTILE_CAP);
    if (num == 1000)
        num = tr_projectile_find_oldest(sim);
    if (num >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "NewProjectile slot %d", num);
    if (num >= sim->projectile_count)
        sim->projectile_count = num + 1;

    proj = &sim->projectiles[num];
    {
        /* SetDefaults does not assign direction, oldDirection, oldPosition,
         * or oldVelocity. Projectile.cs 630-670. Reuse keeps the previous
         * slot values; a fresh slot uses Entity.direction = 1. tape-e3
         * tick 128. */
        int32_t saved_dir = proj->direction;
        /* SetDefaults never assigns minionPos (Projectile.cs 559-700), so a
         * reused slot keeps it; Update sets it for minions (13029). */
        int32_t saved_minion_pos = proj->minion_pos;
        int32_t saved_old_dir = proj->old_direction;
        tr_tick_vec2_t saved_old_pos = proj->old_position;
        tr_tick_vec2_t saved_old_vel = proj->old_velocity;
        rc = apply_set_defaults(sim, proj, type);
        if (rc != TR_TICK_OK)
            return rc;
        rc = apply_trail_cache_length(sim, num, type);
        if (rc != TR_TICK_OK)
            return rc;
        proj->direction = saved_dir;
        if (proj->direction == 0)
            proj->direction = 1;
        proj->old_direction = saved_old_dir;
        proj->old_position = saved_old_pos;
        proj->old_velocity = saved_old_vel;
        proj->minion_pos = saved_minion_pos;
    }
    proj->position.x = x - (float)proj->width * 0.5f;
    proj->position.y = y - (float)proj->height * 0.5f;
    proj->owner = owner;
    proj->velocity.x = vx;
    proj->velocity.y = vy;
    proj->damage = damage;
    proj->knock_back = knock_back;
    /* ApplyStatsFromSource first assignment. Projectile.TML.cs 121. */
    proj->original_damage = damage;
    proj->identity = num;
    /* SetDefaults does not assign whoAmI; the pool slot keeps its index. */
    proj->who_am_i = num;
    proj->gfx_off_y = 0.0f;
    proj->step_speed = 1.0f;
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    wet = tr_collision_wet_collision(&ctx, pos, proj->width, proj->height);
    if (wet < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "NewProjectile WetCollision Projectile.cs 9187");
    proj->wet = wet ? 1u : 0u;
    /* WetCollision writes the Collision.honey / shimmer statics. Collision.cs
     * 1139-1178 (critters lane). */
    sim->world.collision_honey = ctx.honey ? 1u : 0u;
    sim->world.collision_shimmer = ctx.shimmer ? 1u : 0u;
    if (proj->ignore_water)
        proj->wet = 0;
    proj->honey_wet = ctx.honey ? 1u : 0u;
    proj->shimmer_wet = ctx.shimmer ? 1u : 0u;
    if (owner < 0 || owner >= 256)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "NewProjectile owner %d Projectile.cs 9193", owner);
    {
        int32_t *pid = tr_tick_proj_identity(sim, owner, num);
        if (!pid)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED projectileIdentity owner %d (rows 0 and 255 kept)", owner);
        *pid = num;
    }

    if (proj->ai_style == 1) {
        while (proj->velocity.x >= 16.0f || proj->velocity.x <= -16.0f
               || proj->velocity.y >= 16.0f || proj->velocity.y < -16.0f) {
            proj->velocity.x *= 0.97f;
            proj->velocity.y *= 0.97f;
        }
    }
    if (owner == sim->world.my_player) {
        switch (type) {
        case 206: /* Projectile.cs 9206-9208. */
            proj->ai[0] = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 9206u) * 0.0005f;
            proj->ai[1] = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 9207u) * 0.0005f;
            break;
        case 335: /* Projectile.cs 9209-9211. */
            proj->ai[1] = (float)tr_rng_next_max(&sim->main_rand, 4, 9210u);
            break;
        case 358: /* Projectile.cs 9212-9214. */
            proj->ai[1] = (float)tr_rng_next_range(&sim->main_rand, 10, 31, 9213u) * 0.1f;
            break;
        case 406: /* Projectile.cs 9215-9217. */
            proj->ai[1] = (float)tr_rng_next_range(&sim->main_rand, 10, 21, 9216u) * 0.1f;
            break;
        default:
            proj->ai[0] = ai0;
            proj->ai[1] = ai1;
            proj->ai[2] = ai2;
            break;
        }
    }
    if (type == 434) {
        /* Magical Harp seeds its orbit from the spawn position.
         * Projectile.cs 9225-9228. */
        proj->ai[0] = proj->position.x;
        proj->ai[1] = proj->position.y;
    }
    if (type > 0 && type < TR_PROJ_SETS_COUNT) {
        if (tr_proj_sets_needs_uuid(type))
            proj->proj_u_uid = proj->identity;
        if (tr_proj_sets_stardust_dragon(type)) {
            /* Projectile.cs 9236-9240: ai[0] slot index becomes the parent's UUID. */
            int32_t pi = tr_f32_to_i32(proj->ai[0]);
            int32_t num2;

            if (pi < 0 || pi >= TR_TICK_SIM_PROJECTILE_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "StardustDragon ai[0] index Projectile.cs 9237");
            num2 = sim->projectiles[pi].proj_u_uid;
            if (num2 >= 0)
                proj->ai[0] = (float)num2;
        }
        if (owner == sim->world.my_player && tr_proj_sets_is_agolf_ball(type)
            && damage <= 0) {
            /* Projectile.cs 9250-9265: more than 10 of the owner's golf balls
             * kills the one with the least timeLeft. Only the count is ported;
             * the Kill fails closed. */
            int32_t j;
            int32_t num3 = 0;

            for (j = 0; j < TR_TICK_SIM_PROJECTILE_CAP; j++) {
                const tr_tick_projectile_t *q = &sim->projectiles[j];

                if (q->active && q->type > 0 && q->type < TR_PROJ_SETS_COUNT
                    && tr_proj_sets_is_agolf_ball(q->type) && q->owner == owner
                    && q->damage <= 0)
                    num3++;
            }
            if (num3 > 10)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented golf ball cap Kill Projectile.cs 9265");
        }
    }
    if (owner == sim->world.my_player) {
        /* Explosive fuses. Projectile.cs 9268-9334 (critters lane). */
        static const int32_t k_fuse[][2] = {
            {28, 180}, {516, 180}, {519, 180}, {29, 300}, {470, 300}, {637, 300},
            {30, 180}, {517, 180}, {37, 180}, {773, 180}, {75, 180}, {133, 180},
            {136, 180}, {139, 180}, {142, 180}, {397, 180}, {419, 600}, {420, 600},
            {421, 600}, {422, 600}, {588, 180}, {779, 60}, {783, 60}, {443, 300},
            {862, 60}, {863, 60}, {681, 600}, {684, 60}, {706, 120},
            /* Projectile.cs 9346-9347: the 180-tick liquid / grenade rockets. */
            {777, 180}, {781, 180}, {794, 180}, {797, 180}, {800, 180}, {785, 180},
            {788, 180}, {791, 180}, {903, 180}, {904, 180}, {905, 180}, {906, 180},
            {910, 180}, {911, 180}
        };
        size_t fi;
        for (fi = 0; fi < sizeof(k_fuse) / sizeof(k_fuse[0]); fi++) {
            if (k_fuse[fi][0] == type)
                proj->time_left = k_fuse[fi][1];
        }
        if (type == 680 && owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP
            && sim->players[owner].set_squire_t2)
            proj->penetrate = 7;
    }
    if (type == 249) /* Projectile.cs 9366-9367. */
        proj->frame = tr_rng_next_max(&sim->main_rand, 5, 9367u);
    if (owner == sim->world.my_player) {
        /* Player.TryUpdateChannel. Player.cs 43335-43337. */
        if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP) {
            tr_tick_player_t *pl = &sim->players[owner];
            if (pl->channel_shot_cache.projectile_type_expected == type)
                pl->channel_shot_cache.projectile_index_expected = num;
        }
    }
    *out_slot = num;
    return TR_TICK_OK;
}

void tr_projectile_apply_player_source_stats(tr_tick_sim_t *sim, int32_t slot,
                                             const tr_tick_player_t *pl)
{
    /* Projectile.ApplyStatsFromSource for an EntitySource_Parent whose
     * Entity is a player and that carries no item (EntitySource_Mount,
     * Projectile.TML.cs 138-142). */
    tr_tick_projectile_t *proj = &sim->projectiles[slot];
    proj->crit += tr_f32_to_i32(tr_player_total_crit_chance(sim, pl, sim->proj_damage_class[slot])
                                + 5.0e-6f);
    proj->armor_penetration += tr_f32_to_i32(
        tr_player_total_armor_pen(sim, pl, sim->proj_damage_class[slot]) + 5.0e-6f);
}
