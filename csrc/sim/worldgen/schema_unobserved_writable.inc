/* Generated from schema_map.json. Do not hand-edit.
 * schema_sha256 f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420
 * The schema excludes these pass-writable fields because the registered
 * pass closure never reads them. Native state and mutation tests remain
 * required. Oracle comparison is unavailable for these fields.
 */
static const sb_writable_t k_schema_unobserved_writable[] = {
    {"Main.cloudBGActive", 0},
    {"Main.hellBackStyle", 0},
    {"Main.iceBackStyle", 0},
    {"Main.jungleBackStyle", 0},
    {"Main.maxRaining", 0},
    {"Main.numClouds", 0},
    {"Main.oceanBG", 0},
    {"Main.slimeRainTime", 0},
    {"Main.worldID", 0},
    {"WorldGen.SavedOreTiers.Gold", 0},
    {"WorldGen._genRandSeed", 0},
    {"Liquid.skipCount", 4},
    {"Main.liquid", 4},
    {"Main.liquidBuffer", 4},
};

enum { k_schema_unobserved_writable_count =
    (int)(sizeof(k_schema_unobserved_writable)
          / sizeof(k_schema_unobserved_writable[0])) };
