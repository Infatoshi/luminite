/* Generated from schema_map.json. Do not hand-edit.
 * schema_sha256 3c8bf16862da006f80360cfa72aa6f6535ff0cbe612788723dbb27124b1acf6e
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
    {"GenVars.JungleX", 1},
    {"GenVars.surfaceCavesBeachAvoidance", 1},
    {"Liquid.skipCount", 4},
};

enum { k_schema_unobserved_writable_count =
    (int)(sizeof(k_schema_unobserved_writable)
          / sizeof(k_schema_unobserved_writable[0])) };
