/* Prints projectile default rows in the oracle dump json encoding.
 * Uses only public accessors from projectile_defaults.h. */

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include "terraria/tables/projectile_defaults.h"

static void emit_str(const char *s)
{
    const unsigned char *p;
    if (s == NULL) {
        fputs("null", stdout);
        return;
    }
    fputc('"', stdout);
    p = (const unsigned char *)s;
    for (; *p != 0; p++) {
        unsigned char c;
        c = *p;
        if (c == '"' || c == '\\') {
            fputc('\\', stdout);
            fputc((int)c, stdout);
        } else if (c == '\n') {
            fputs("\\n", stdout);
        } else if (c < 0x20u) {
            fprintf(stdout, "\\u%04x", (unsigned)c);
        } else {
            fputc((int)c, stdout);
        }
    }
    fputc('"', stdout);
}

static void emit_f32(uint32_t bits)
{
    const char *val;
    val = tr_projectile_defaults_f32_json_value(bits);
    fprintf(stdout, "{\"bits\":\"%08x\",\"value\":%s}", bits, val);
}

static void emit_row(int32_t id)
{
    int32_t i;
    int32_t n;
    fputc('{', stdout);
    fputs("\"<ContinuouslyUpdateDamageStats>k__BackingField\":", stdout);
    fputs(tr_projectile_defaults_ContinuouslyUpdateDamageStats(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"<ModProjectile>k__BackingField\":", stdout);
    (void)tr_projectile_defaults_ModProjectile(id);
    fputs("null", stdout);
    fputc(',', stdout);
    fputs("\"<OriginalArmorPenetration>k__BackingField\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_OriginalArmorPenetration(id));
    fputc(',', stdout);
    fputs("\"<OriginalCritChance>k__BackingField\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_OriginalCritChance(id));
    fputc(',', stdout);
    fputs("\"WhipPointsForCollision\":", stdout);
    n = tr_projectile_defaults_WhipPointsForCollision_count(id);
    fputc('[', stdout);
    for (i = 0; i < n; i++) {
        if (i != 0)
            fputc(',', stdout);
        fprintf(stderr, "FAIL projectile_defaults nonempty empty-list\n");
        abort();
    }
    fputc(']', stdout);
    fputc(',', stdout);
    fputs("\"WhipSettings\":", stdout);
    fputc('{', stdout);
    fputs("\"RangeMultiplier\":", stdout);
    emit_f32(tr_projectile_defaults_WhipSettings_RangeMultiplier_bits(id));
    fputc(',', stdout);
    fputs("\"Segments\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_WhipSettings_Segments(id));
    fputc('}', stdout);
    fputc(',', stdout);
    fputs("\"_armorPenetration\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults__armorPenetration(id));
    fputc(',', stdout);
    fputs("\"_crit\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults__crit(id));
    fputc(',', stdout);
    fputs("\"_damageClass\":", stdout);
    fputc('{', stdout);
    fputs("\"clr_type\":", stdout);
    emit_str(tr_projectile_defaults__damageClass_clr_type(id));
    fputc(',', stdout);
    fputs("\"type_id\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults__damageClass_type_id(id));
    fputc('}', stdout);
    fputc(',', stdout);
    fputs("\"_globals\":", stdout);
    if (tr_projectile_defaults__globals_is_null(id)) {
        fputs("null", stdout);
    } else {
        fputc('{', stdout);
        fputs("\"clr_type\":", stdout);
    emit_str(tr_projectile_defaults__globals_clr_type(id));
        fputc('}', stdout);
    }
    fputc(',', stdout);
    fputs("\"active\":", stdout);
    fputs(tr_projectile_defaults_active(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"ai\":", stdout);
    n = tr_projectile_defaults_ai_count(id);
    fputc('[', stdout);
    for (i = 0; i < n; i++) {
        if (i != 0)
            fputc(',', stdout);
        emit_f32(tr_projectile_defaults_ai_bits(id, i));
    }
    fputc(']', stdout);
    fputc(',', stdout);
    fputs("\"aiStyle\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_aiStyle(id));
    fputc(',', stdout);
    fputs("\"alpha\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_alpha(id));
    fputc(',', stdout);
    fputs("\"appliesImmunityTimeOnSingleHits\":", stdout);
    fputs(tr_projectile_defaults_appliesImmunityTimeOnSingleHits(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"arrow\":", stdout);
    fputs(tr_projectile_defaults_arrow(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"bannerIdToRespondTo\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_bannerIdToRespondTo(id));
    fputc(',', stdout);
    fputs("\"bobber\":", stdout);
    fputs(tr_projectile_defaults_bobber(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"coldDamage\":", stdout);
    fputs(tr_projectile_defaults_coldDamage(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"counterweight\":", stdout);
    fputs(tr_projectile_defaults_counterweight(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"damage\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_damage(id));
    fputc(',', stdout);
    fputs("\"decidesManualFallThrough\":", stdout);
    fputs(tr_projectile_defaults_decidesManualFallThrough(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"direction\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_direction(id));
    fputc(',', stdout);
    fputs("\"entityId\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_entityId(id));
    fputc(',', stdout);
    fputs("\"extraUpdates\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_extraUpdates(id));
    fputc(',', stdout);
    fputs("\"frame\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_frame(id));
    fputc(',', stdout);
    fputs("\"frameCounter\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_frameCounter(id));
    fputc(',', stdout);
    fputs("\"friendly\":", stdout);
    fputs(tr_projectile_defaults_friendly(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"gfxOffY\":", stdout);
    emit_f32(tr_projectile_defaults_gfxOffY_bits(id));
    fputc(',', stdout);
    fputs("\"glowMask\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_glowMask(id));
    fputc(',', stdout);
    fputs("\"height\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_height(id));
    fputc(',', stdout);
    fputs("\"hide\":", stdout);
    fputs(tr_projectile_defaults_hide(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"honeyWet\":", stdout);
    fputs(tr_projectile_defaults_honeyWet(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"hostile\":", stdout);
    fputs(tr_projectile_defaults_hostile(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"id\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_id(id));
    fputc(',', stdout);
    fputs("\"idStaticNPCHitCooldown\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_idStaticNPCHitCooldown(id));
    fputc(',', stdout);
    fputs("\"identity\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_identity(id));
    fputc(',', stdout);
    fputs("\"ignoreWater\":", stdout);
    fputs(tr_projectile_defaults_ignoreWater(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"isAPreviewDummy\":", stdout);
    fputs(tr_projectile_defaults_isAPreviewDummy(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"knockBack\":", stdout);
    emit_f32(tr_projectile_defaults_knockBack_bits(id));
    fputc(',', stdout);
    fputs("\"lavaWet\":", stdout);
    fputs(tr_projectile_defaults_lavaWet(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"light\":", stdout);
    emit_f32(tr_projectile_defaults_light_bits(id));
    fputc(',', stdout);
    fputs("\"localAI\":", stdout);
    n = tr_projectile_defaults_localAI_count(id);
    fputc('[', stdout);
    for (i = 0; i < n; i++) {
        if (i != 0)
            fputc(',', stdout);
        emit_f32(tr_projectile_defaults_localAI_bits(id, i));
    }
    fputc(']', stdout);
    fputc(',', stdout);
    fputs("\"localNPCHitCooldown\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_localNPCHitCooldown(id));
    fputc(',', stdout);
    fputs("\"localNPCImmunity\":", stdout);
    n = tr_projectile_defaults_localNPCImmunity_count(id);
    fputc('[', stdout);
    for (i = 0; i < n; i++) {
        if (i != 0)
            fputc(',', stdout);
        fprintf(stdout, "%d", (int)tr_projectile_defaults_localNPCImmunity_at(id, i));
    }
    fputc(']', stdout);
    fputc(',', stdout);
    fputs("\"manualDirectionChange\":", stdout);
    fputs(tr_projectile_defaults_manualDirectionChange(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"maxPenetrate\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_maxPenetrate(id));
    fputc(',', stdout);
    fputs("\"minion\":", stdout);
    fputs(tr_projectile_defaults_minion(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"minionPos\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_minionPos(id));
    fputc(',', stdout);
    fputs("\"minionSlots\":", stdout);
    emit_f32(tr_projectile_defaults_minionSlots_bits(id));
    fputc(',', stdout);
    fputs("\"miscText\":", stdout);
    emit_str(tr_projectile_defaults_miscText(id));
    fputc(',', stdout);
    fputs("\"nameOverride\":", stdout);
    (void)tr_projectile_defaults_nameOverride(id);
    fputs("null", stdout);
    fputc(',', stdout);
    fputs("\"netImportant\":", stdout);
    fputs(tr_projectile_defaults_netImportant(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"netSpam\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_netSpam(id));
    fputc(',', stdout);
    fputs("\"netUpdate\":", stdout);
    fputs(tr_projectile_defaults_netUpdate(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"netUpdate2\":", stdout);
    fputs(tr_projectile_defaults_netUpdate2(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"noDropItem\":", stdout);
    fputs(tr_projectile_defaults_noDropItem(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"noEnchantmentVisuals\":", stdout);
    fputs(tr_projectile_defaults_noEnchantmentVisuals(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"noEnchantments\":", stdout);
    fputs(tr_projectile_defaults_noEnchantments(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"npcProj\":", stdout);
    fputs(tr_projectile_defaults_npcProj(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"numHits\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_numHits(id));
    fputc(',', stdout);
    fputs("\"numUpdates\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_numUpdates(id));
    fputc(',', stdout);
    fputs("\"oldDirection\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_oldDirection(id));
    fputc(',', stdout);
    fputs("\"oldPos\":", stdout);
    n = tr_projectile_defaults_oldPos_count(id);
    fputc('[', stdout);
    for (i = 0; i < n; i++) {
        if (i != 0)
            fputc(',', stdout);
        fputs("{\"x\":", stdout);
        emit_f32(tr_projectile_defaults_oldPos_x_bits(id, i));
        fputs(",\"y\":", stdout);
        emit_f32(tr_projectile_defaults_oldPos_y_bits(id, i));
        fputc('}', stdout);
    }
    fputc(']', stdout);
    fputc(',', stdout);
    fputs("\"oldPosition\":", stdout);
    fputc('{', stdout);
    fputs("\"x\":", stdout);
    emit_f32(tr_projectile_defaults_oldPosition_x_bits(id));
    fputc(',', stdout);
    fputs("\"y\":", stdout);
    emit_f32(tr_projectile_defaults_oldPosition_y_bits(id));
    fputc('}', stdout);
    fputc(',', stdout);
    fputs("\"oldRot\":", stdout);
    n = tr_projectile_defaults_oldRot_count(id);
    fputc('[', stdout);
    for (i = 0; i < n; i++) {
        if (i != 0)
            fputc(',', stdout);
        emit_f32(tr_projectile_defaults_oldRot_bits(id, i));
    }
    fputc(']', stdout);
    fputc(',', stdout);
    fputs("\"oldSpriteDirection\":", stdout);
    n = tr_projectile_defaults_oldSpriteDirection_count(id);
    fputc('[', stdout);
    for (i = 0; i < n; i++) {
        if (i != 0)
            fputc(',', stdout);
        fprintf(stdout, "%d", (int)tr_projectile_defaults_oldSpriteDirection_at(id, i));
    }
    fputc(']', stdout);
    fputc(',', stdout);
    fputs("\"oldVelocity\":", stdout);
    fputc('{', stdout);
    fputs("\"x\":", stdout);
    emit_f32(tr_projectile_defaults_oldVelocity_x_bits(id));
    fputc(',', stdout);
    fputs("\"y\":", stdout);
    emit_f32(tr_projectile_defaults_oldVelocity_y_bits(id));
    fputc('}', stdout);
    fputc(',', stdout);
    fputs("\"originalDamage\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_originalDamage(id));
    fputc(',', stdout);
    fputs("\"originatedFromActivableTile\":", stdout);
    fputs(tr_projectile_defaults_originatedFromActivableTile(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"owner\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_owner(id));
    fputc(',', stdout);
    fputs("\"ownerHitCheck\":", stdout);
    fputs(tr_projectile_defaults_ownerHitCheck(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"ownerHitCheckDistance\":", stdout);
    emit_f32(tr_projectile_defaults_ownerHitCheckDistance_bits(id));
    fputc(',', stdout);
    fputs("\"penetrate\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_penetrate(id));
    fputc(',', stdout);
    fputs("\"playerImmune\":", stdout);
    n = tr_projectile_defaults_playerImmune_count(id);
    fputc('[', stdout);
    for (i = 0; i < n; i++) {
        if (i != 0)
            fputc(',', stdout);
        fprintf(stdout, "%d", (int)tr_projectile_defaults_playerImmune_at(id, i));
    }
    fputc(']', stdout);
    fputc(',', stdout);
    fputs("\"position\":", stdout);
    fputc('{', stdout);
    fputs("\"x\":", stdout);
    emit_f32(tr_projectile_defaults_position_x_bits(id));
    fputc(',', stdout);
    fputs("\"y\":", stdout);
    emit_f32(tr_projectile_defaults_position_y_bits(id));
    fputc('}', stdout);
    fputc(',', stdout);
    fputs("\"projUUID\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_projUUID(id));
    fputc(',', stdout);
    fputs("\"reflected\":", stdout);
    fputs(tr_projectile_defaults_reflected(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"restrikeDelay\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_restrikeDelay(id));
    fputc(',', stdout);
    fputs("\"rotation\":", stdout);
    emit_f32(tr_projectile_defaults_rotation_bits(id));
    fputc(',', stdout);
    fputs("\"scale\":", stdout);
    emit_f32(tr_projectile_defaults_scale_bits(id));
    fputc(',', stdout);
    fputs("\"sentry\":", stdout);
    fputs(tr_projectile_defaults_sentry(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"shimmerWet\":", stdout);
    fputs(tr_projectile_defaults_shimmerWet(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"shouldFallThrough\":", stdout);
    fputs(tr_projectile_defaults_shouldFallThrough(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"soundDelay\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_soundDelay(id));
    fputc(',', stdout);
    fputs("\"spriteDirection\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_spriteDirection(id));
    fputc(',', stdout);
    fputs("\"stepSpeed\":", stdout);
    emit_f32(tr_projectile_defaults_stepSpeed_bits(id));
    fputc(',', stdout);
    fputs("\"stopsDealingDamageAfterPenetrateHits\":", stdout);
    fputs(tr_projectile_defaults_stopsDealingDamageAfterPenetrateHits(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"tileCollide\":", stdout);
    fputs(tr_projectile_defaults_tileCollide(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"timeLeft\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_timeLeft(id));
    fputc(',', stdout);
    fputs("\"trap\":", stdout);
    fputs(tr_projectile_defaults_trap(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"type\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_type(id));
    fputc(',', stdout);
    fputs("\"usesIDStaticNPCImmunity\":", stdout);
    fputs(tr_projectile_defaults_usesIDStaticNPCImmunity(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"usesLocalNPCImmunity\":", stdout);
    fputs(tr_projectile_defaults_usesLocalNPCImmunity(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"usesOwnerMeleeHitCD\":", stdout);
    fputs(tr_projectile_defaults_usesOwnerMeleeHitCD(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"velocity\":", stdout);
    fputc('{', stdout);
    fputs("\"x\":", stdout);
    emit_f32(tr_projectile_defaults_velocity_x_bits(id));
    fputc(',', stdout);
    fputs("\"y\":", stdout);
    emit_f32(tr_projectile_defaults_velocity_y_bits(id));
    fputc('}', stdout);
    fputc(',', stdout);
    fputs("\"wet\":", stdout);
    fputs(tr_projectile_defaults_wet(id) ? "true" : "false", stdout);
    fputc(',', stdout);
    fputs("\"wetCount\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_wetCount(id));
    fputc(',', stdout);
    fputs("\"whoAmI\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_whoAmI(id));
    fputc(',', stdout);
    fputs("\"width\":", stdout);
    fprintf(stdout, "%d", (int)tr_projectile_defaults_width(id));
    fputc('}', stdout);
}

int main(void)
{
    int32_t id;
    int32_t count;
    count = tr_projectile_defaults_count();
    for (id = 0; id < count; id++) {
        emit_row(id);
        fputc('\n', stdout);
    }
    return 0;
}
