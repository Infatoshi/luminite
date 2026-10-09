#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_sim.h"
#include "worldgen_accept.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static const char *const k_b0 =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b000";
static const char *const k_b1 =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b001";
static const char *const k_b2 =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b002";
static const char *const k_b3 =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b003";
static const char *const k_b7 =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b007";
static const char *const k_b8 =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b008";
static const char *const k_b15 =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b015";
static const char *const k_b42 =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b042";
static const char *const k_b43 =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b043";

static const char *const k_cap_a =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a";
static const char *const k_side_a =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a";
static const char *const k_p003_path =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p003.json";
static const char *const k_p018_path =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p018.json";
static const char *const k_b003_a =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b003";
static const char *const k_b004_a =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b004";

static const char *const k_bin =
    "7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f";
static const char *const k_src =
    "881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95";
static const char *const k_sch =
    "f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420";

/* Scratch files under a private mkdtemp per run (set in main), so
 * concurrent make test runs in other worktrees do not race. */
static char k_tmp_dir[64];
static char k_tmp_conf[128];
static char k_fx_dir[128];
static char k_fx_sections[128];
static char k_fx_man[160];
static char k_fx_id[160];

static int scratch_init(void)
{
    snprintf(k_tmp_dir, sizeof(k_tmp_dir), "/tmp/luminite-worldgen-accept-XXXXXX");
    if (!mkdtemp(k_tmp_dir)) {
        fprintf(stderr, "FAIL mkdtemp %s\n", k_tmp_dir);
        return -1;
    }
    snprintf(k_tmp_conf, sizeof(k_tmp_conf), "%s/accept-test.conf", k_tmp_dir);
    snprintf(k_fx_dir, sizeof(k_fx_dir), "%s/fx", k_tmp_dir);
    snprintf(k_fx_sections, sizeof(k_fx_sections), "%s/fx/sections", k_tmp_dir);
    snprintf(k_fx_man, sizeof(k_fx_man), "%s/fx/manifest.json", k_tmp_dir);
    snprintf(k_fx_id, sizeof(k_fx_id), "%s/fx/sections/identity.json", k_tmp_dir);
    return 0;
}

static void scratch_remove(void)
{
    char cmd[96];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", k_tmp_dir);
    if (system(cmd) != 0)
        fprintf(stderr, "warning: could not remove %s\n", k_tmp_dir);
}

static const uint64_t k_p003_gen_calls = 96015;
static const uint64_t k_p003_gen_digest = 0x6696febd4ccafba0ULL;
static const uint64_t k_p003_gen_state = 0x695f946f83e54464ULL;
static const uint64_t k_p003_main_digest = 0xcbf29ce484222325ULL;
static const uint64_t k_p003_main_state = 0x26de7dd5e150eddaULL;
static const uint64_t k_p003_final_block_digest = 0x646c5c5ace388177ULL;

static const uint64_t k_p003_block_digest[24] = {
    0xfdbf1a1370b995baULL, 0xb65df33d5a49e0afULL, 0x7b34429f8f56c45dULL,
    0x4aebc72f74742877ULL, 0xe5b94fe519fe8e58ULL, 0x93e6e09c5b32464bULL,
    0x68772f633387f24fULL, 0x3bc3848b109deb0dULL, 0xf3c4c24bd6621d28ULL,
    0x35dffa608a4f5d98ULL, 0x4cb1ef0a560d1010ULL, 0x898e77e85dd6d97dULL,
    0xc4d488c6853b61f7ULL, 0xc859755ab4c4aa0dULL, 0x49db1631da3e9455ULL,
    0x32d78e237dfe4ad5ULL, 0x933bfbf43e588150ULL, 0xe22d191497beff06ULL,
    0x23fd27b8cbdc6b02ULL, 0xdc697812e7754e47ULL, 0xd010ca25bce178ffULL,
    0x8d24111739a8a5caULL, 0xdb8a94b62bd48145ULL, 0x646c5c5ace388177ULL
};

static const uint64_t k_p018_gen_calls = 37055533;
static const uint64_t k_p018_gen_digest = 0x541651bb5a6b4f66ULL;
static const uint64_t k_p018_gen_state = 0xe7b55ceb96cfb5a8ULL;
static const uint64_t k_p018_main_digest = 0xcbf29ce484222325ULL;
static const uint64_t k_p018_main_state = 0x26de7dd5e150eddaULL;
static const uint64_t k_p018_full_blocks = 9046;
static const uint64_t k_p018_block_count = 9047;
static const uint64_t k_p018_partial_calls = 3117;
static const uint64_t k_p018_block0_digest = 0xac6e8bf1645c4ac4ULL;
static const uint64_t k_p018_block1_digest = 0x21ba8d6b931dff26ULL;
static const uint64_t k_p018_block4095_digest = 0xe3c1e45b2d435e25ULL;
static const uint64_t k_p018_block4096_digest = 0xb36bfd2b2b63eb9bULL;
static const uint64_t k_p018_block9045_digest = 0xb205726e0e7c65b5ULL;
static const uint64_t k_p018_final_block_digest = 0x277029c113a4a987ULL;

static int contains(const char *hay, const char *needle)
{
    return hay != NULL && needle != NULL && strstr(hay, needle) != NULL;
}

static int ensure_dir(const char *path)
{
    if (mkdir(path, 0775) != 0) {
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode))
            return -1;
    }
    return 0;
}

static int write_file(const char *path, const char *body)
{
    FILE *file;
    if (ensure_dir(k_tmp_dir) != 0)
        return -1;
    file = fopen(path, "w");
    if (!file)
        return -1;
    if (fputs(body, file) < 0) {
        fclose(file);
        return -1;
    }
    fclose(file);
    return 0;
}

static int write_file_n(const char *path, const char *body, size_t n)
{
    FILE *file;
    if (ensure_dir(k_tmp_dir) != 0)
        return -1;
    file = fopen(path, "w");
    if (!file)
        return -1;
    if (fwrite(body, 1, n, file) != n) {
        fclose(file);
        return -1;
    }
    fclose(file);
    return 0;
}

static int format_id_json(char *out, size_t cap)
{
    int w = snprintf(out, cap,
                     "{\"oracle_binary_sha256\":\"%s\",\"oracle_source_sha256\":\"%s\","
                     "\"schema_sha256\":\"%s\"}",
                     k_bin, k_src, k_sch);
    if (w < 0 || (size_t)w >= cap)
        return -1;
    return 0;
}

static int write_fixture(const char *manifest_body, const char *identity_body)
{
    if (ensure_dir(k_tmp_dir) != 0 || ensure_dir(k_fx_dir) != 0
        || ensure_dir(k_fx_sections) != 0)
        return -1;
    if (write_file(k_fx_man, manifest_body) != 0)
        return -1;
    if (write_file(k_fx_id, identity_body) != 0)
        return -1;
    return 0;
}

static int set_range(tr_wg_accept_config_t *config, const char *start,
                     const char *end, FILE *err)
{
    if (tr_wg_accept_set_key(config, "pass.start", start, 0, err) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (tr_wg_accept_set_key(config, "pass.end", end, 0, err) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    return TR_WG_ACCEPT_OK;
}

static int set_oracle_identity(tr_wg_accept_config_t *config, FILE *err)
{
    if (tr_wg_accept_set_key(config, "oracle.binary_sha256", k_bin, 0, err)
        != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (tr_wg_accept_set_key(config, "oracle.source_sha256", k_src, 0, err)
        != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (tr_wg_accept_set_key(config, "oracle.schema_sha256", k_sch, 0, err)
        != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    return TR_WG_ACCEPT_OK;
}

static int run_conf_body(const char *body, char *outbuf, size_t outcap,
                         char *errbuf, size_t errcap, int *rc_out)
{
    tr_wg_accept_config_t *config;
    FILE *out;
    FILE *err;
    int rc;
    char *argv[4];
    CHECK(write_file(k_tmp_conf, body) == 0);
    config = calloc(1, sizeof(*config));
    CHECK(config != NULL);
    memset(outbuf, 0, outcap);
    memset(errbuf, 0, errcap);
    out = fmemopen(outbuf, outcap, "w+");
    err = fmemopen(errbuf, errcap, "w+");
    CHECK(out != NULL && err != NULL);
    argv[0] = "worldgen_accept";
    argv[1] = "--conf";
    argv[2] = (char *)k_tmp_conf;
    argv[3] = NULL;
    rc = tr_wg_accept_parse_args(config, 3, argv, err);
    if (rc == TR_WG_ACCEPT_OK)
        rc = tr_wg_accept_validate(config, err);
    if (rc == TR_WG_ACCEPT_OK)
        rc = tr_wg_accept_run(config, out, err);
    fclose(out);
    fclose(err);
    *rc_out = rc;
    free(config);
    return 0;
}

static int test_unknown_key(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    rc = tr_wg_accept_set_key(&config, "world.seed", "12345", 0, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "unknown key"));
    CHECK(contains(buf, "world.seed"));
    return 0;
}

static int test_validation_options(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    CHECK(config.diff_radius == 8);
    CHECK(config.diff_max_samples == 64);
    CHECK(tr_wg_accept_set_key(&config, "validation.level", "isolated", 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(config.isolated_only == 1);
    CHECK(tr_wg_accept_set_key(&config, "diff.center_x", "1200", 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "diff.center_y", "804", 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "diff.radius", "16", 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "diff.max_samples", "32", 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(config.diff_center_x == 1200 && config.diff_center_y == 804);
    CHECK(config.diff_radius == 16 && config.diff_max_samples == 32);
    tr_wg_accept_config_init(&config);
    rc = tr_wg_accept_set_key(&config, "validation.level", "quick", 0, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "expected exact or isolated"));
    return 0;
}

static int test_relative_path(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    rc = tr_wg_accept_set_key(&config, "fixture.boundary_0", "relative/b000", 0,
                              err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "fixture path must be absolute"));
    return 0;
}

static int test_relative_conf(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    char *argv[] = {"worldgen_accept", "--conf", "relative.conf", NULL};
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_args(&config, 3, argv, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "path must be absolute"));
    return 0;
}

static int test_missing_fixture(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    CHECK(set_range(&config, "0", "1", err) == TR_WG_ACCEPT_OK);
    rc = tr_wg_accept_validate(&config, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "missing fixture"));
    return 0;
}

static int test_unsupported_pass(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    CHECK(tr_wg_accept_set_key(&config, "pass.id", "19", 0, err) == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_0", k_b0, 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_3", k_b3, 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_4", k_b3, 0, err)
          == TR_WG_ACCEPT_OK);
    rc = tr_wg_accept_validate(&config, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "unsupported pass"));
    return 0;
}

static int test_missing_evidence(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    CHECK(set_range(&config, "0", "1", err) == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_0",
                               "/home/infatoshi/dev/luminite/out/hellstone/builder-acceptance/missing-b000",
                               0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_1",
                               "/home/infatoshi/dev/luminite/out/hellstone/builder-acceptance/missing-b001",
                               0, err)
          == TR_WG_ACCEPT_OK);
    rc = tr_wg_accept_validate(&config, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "missing evidence"));
    return 0;
}

static int test_passing_current_case(void)
{
    char outbuf[8192];
    char errbuf[8192];
    int rc;
    const char *body =
        "pass.start = 0\n"
        "pass.end = 3\n"
        "fixture.boundary_0 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b000\n"
        "fixture.boundary_1 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b001\n"
        "fixture.boundary_2 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b002\n"
        "fixture.boundary_3 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b003\n";
    CHECK(run_conf_body(body, outbuf, sizeof(outbuf), errbuf, sizeof(errbuf), &rc)
          == 0);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL passing current case rc=%d err=%s\n", rc, errbuf);
        return 1;
    }
    CHECK(contains(outbuf, "PASS isolated [0,3)"));
    CHECK(contains(outbuf, "native_rng"));
    CHECK(contains(outbuf, "oracle_rng_transcript_comparison=UNAVAILABLE"));
    CHECK(!contains(outbuf, "oracle_rng_transcript_comparison=PASS"));
    CHECK(!contains(errbuf, "oracle_rng_transcript_comparison=PASS"));
    (void)k_b1;
    (void)k_b2;
    return 0;
}

static int test_contiguous_pass_7(void)
{
    char outbuf[8192];
    char errbuf[8192];
    int rc;
    const char *body =
        "pass.start = 7\n"
        "pass.end = 8\n"
        "oracle.binary_sha256 = 7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f\n"
        "oracle.source_sha256 = 881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95\n"
        "oracle.schema_sha256 = f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420\n"
        "oracle.rng_sidecar = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p007.json\n"
        "fixture.boundary_0 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b000\n"
        "fixture.boundary_7 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b007\n"
        "fixture.boundary_8 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b008\n";
    CHECK(run_conf_body(body, outbuf, sizeof(outbuf), errbuf, sizeof(errbuf), &rc)
          == 0);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL contiguous pass 7 rc=%d err=%s\n", rc, errbuf);
        return 1;
    }
    CHECK(contains(outbuf, "PASS isolated [7,8)"));
    CHECK(contains(outbuf, "PASS prefix [0,7)"));
    CHECK(contains(outbuf, "PASS prefix [0,8)"));
    CHECK(contains(outbuf, "native_rng"));
    CHECK(contains(outbuf, "oracle_rng_transcript_comparison=PASS"));
    CHECK(contains(outbuf, "oracle_rng_draw_count_comparison=PASS"));
    CHECK(!contains(outbuf, "oracle_rng_transcript_comparison=UNAVAILABLE"));
    CHECK(!contains(outbuf, "prefix [0,42)"));
    CHECK(!contains(outbuf, "prefix [0,43)"));
    (void)k_b7;
    (void)k_b8;
    return 0;
}

static int test_sparse_pass_42(void)
{
    char outbuf[8192];
    char errbuf[8192];
    int rc;
    const char *body =
        "pass.id = 42\n"
        "oracle.binary_sha256 = 7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f\n"
        "oracle.source_sha256 = 881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95\n"
        "oracle.schema_sha256 = f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420\n"
        "oracle.rng_sidecar = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p042.json\n"
        "fixture.boundary_0 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b000\n"
        "fixture.boundary_15 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b015\n"
        "fixture.boundary_18 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b018\n"
        "fixture.boundary_42 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b042\n"
        "fixture.boundary_43 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b043\n";
    CHECK(run_conf_body(body, outbuf, sizeof(outbuf), errbuf, sizeof(errbuf), &rc)
          == 0);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL sparse pass 42 rc=%d err=%s\n", rc, errbuf);
        return 1;
    }
    CHECK(contains(outbuf, "PASS isolated [42,43)"));
    CHECK(contains(outbuf, "PASS prefix [0,18)"));
    CHECK(!contains(outbuf, "prefix [0,42)"));
    CHECK(!contains(outbuf, "prefix [0,43)"));
    CHECK(contains(outbuf, "native_rng"));
    CHECK(contains(outbuf, "oracle_rng_transcript_comparison=PASS"));
    CHECK(contains(outbuf, "oracle_rng_draw_count_comparison=PASS"));
    CHECK(!contains(outbuf, "oracle_rng_transcript_comparison=UNAVAILABLE"));
    (void)k_b15;
    (void)k_b42;
    (void)k_b43;
    return 0;
}

static int test_missing_boundary_15_sparse_42(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    CHECK(tr_wg_accept_set_key(&config, "pass.id", "42", 0, err) == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_0", k_b0, 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_42", k_b42, 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_43", k_b43, 0, err)
          == TR_WG_ACCEPT_OK);
    rc = tr_wg_accept_validate(&config, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "missing fixture"));
    return 0;
}

static int test_single_pass_missing_sidecar(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    char in_path[TR_WG_ACCEPT_PATH_CAP];
    char out_path[TR_WG_ACCEPT_PATH_CAP];
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    CHECK(tr_wg_accept_set_key(&config, "pass.id", "0", 0, err) == TR_WG_ACCEPT_OK);
    CHECK(set_oracle_identity(&config, err) == TR_WG_ACCEPT_OK);
    (void)snprintf(in_path, sizeof(in_path), "%s/b000", k_cap_a);
    (void)snprintf(out_path, sizeof(out_path), "%s/b001", k_cap_a);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_0", in_path, 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_1", out_path, 0, err)
          == TR_WG_ACCEPT_OK);
    rc = tr_wg_accept_validate(&config, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "missing evidence"));
    CHECK(contains(buf, "oracle.rng_sidecar"));
    return 0;
}

static int test_relative_sidecar(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    rc = tr_wg_accept_set_key(&config, "oracle.rng_sidecar", "sidecars-a/p000.json",
                              0, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "path must be absolute"));
    return 0;
}

static int test_duplicate_oracle_key(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    CHECK(tr_wg_accept_set_key(&config, "oracle.binary_sha256", k_bin, 0, err)
          == TR_WG_ACCEPT_OK);
    rc = tr_wg_accept_set_key(&config, "oracle.binary_sha256", k_bin, 0, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "duplicate key"));
    return 0;
}

static int test_malformed_sha256(void)
{
    tr_wg_accept_config_t config;
    char buf[1024];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    rc = tr_wg_accept_set_key(&config, "oracle.schema_sha256",
                              "3C8BF16862DA006F80360CFA72AA6F6535FF0CBE612788723DBB27124B1ACF6E",
                              0, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "malformed sha256"));
    return 0;
}

static int test_identity_mismatch(void)
{
    tr_wg_accept_config_t config;
    char buf[2048];
    FILE *err;
    int rc;
    char side[TR_WG_ACCEPT_PATH_CAP];
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    tr_wg_accept_config_init(&config);
    CHECK(tr_wg_accept_set_key(&config, "pass.id", "0", 0, err) == TR_WG_ACCEPT_OK);
    CHECK(set_oracle_identity(&config, err) == TR_WG_ACCEPT_OK);
    memset(config.oracle_binary_sha256, '0', TR_WG_ACCEPT_SHA256_LEN);
    config.oracle_binary_sha256[TR_WG_ACCEPT_SHA256_LEN] = '\0';
    (void)snprintf(side, sizeof(side), "%s/p000.json", k_side_a);
    CHECK(tr_wg_accept_set_key(&config, "oracle.rng_sidecar", side, 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_0", k_b0, 0, err)
          == TR_WG_ACCEPT_OK);
    CHECK(tr_wg_accept_set_key(&config, "fixture.boundary_1", k_b1, 0, err)
          == TR_WG_ACCEPT_OK);
    rc = tr_wg_accept_validate(&config, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "inconsistent evidence"));
    return 0;
}

static int expect_identity_fail(const char *manifest, const char *identity,
                                const char *needle)
{
    char buf[2048];
    FILE *err;
    int rc;
    CHECK(write_fixture(manifest, identity) == 0);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_check_fixture_identity(k_fx_dir, k_bin, k_src, k_sch, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_CONFIG) {
        fprintf(stderr, "FAIL identity expected CONFIG rc=%d needle=%s err=%s\n",
                rc, needle, buf);
        return 1;
    }
    if (!contains(buf, needle)) {
        fprintf(stderr, "FAIL identity err missing '%s': %s\n", needle, buf);
        return 1;
    }
    return 0;
}

static int test_identity_json_adversarial(void)
{
    char id[512];
    char man[1024];
    char dup_id[768];
    char dup_man[1024];
    char buf[2048];
    FILE *err;
    int rc;
    CHECK(format_id_json(id, sizeof(id)) == 0);
    CHECK(snprintf(man, sizeof(man), "{\"identity\":%s}", id) < (int)sizeof(man));
    CHECK(write_fixture(man, id) == 0);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_check_fixture_identity(k_fx_dir, k_bin, k_src, k_sch, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL valid identity fixture rc=%d err=%s\n", rc, buf);
        return 1;
    }
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_check_fixture_identity(k_b003_a, k_bin, k_src, k_sch, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL capture-a b003 identity rc=%d err=%s\n", rc, buf);
        return 1;
    }

    CHECK(snprintf(man, sizeof(man),
                   "{\"schema_sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\","
                   "\"identity\":%s}",
                   id)
          < (int)sizeof(man));
    CHECK(write_fixture(man, id) == 0);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_check_fixture_identity(k_fx_dir, k_bin, k_src, k_sch, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL top-level schema_sha256 must be ignored rc=%d err=%s\n",
                rc, buf);
        return 1;
    }

    CHECK(expect_identity_fail("{", id, "malformed") == 0);
    CHECK(expect_identity_fail("{\"identity\":", id, "malformed") == 0);
    CHECK(expect_identity_fail("[]", id, "malformed") == 0);
    CHECK(expect_identity_fail("{\"identity\":[]}", id, "identity object") == 0);
    CHECK(write_fixture(man, id) == 0);
    CHECK(write_file_n(k_fx_id, id, 12) == 0);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    CHECK(snprintf(man, sizeof(man), "{\"identity\":%s}", id) < (int)sizeof(man));
    CHECK(write_file(k_fx_man, man) == 0);
    rc = tr_wg_accept_check_fixture_identity(k_fx_dir, k_bin, k_src, k_sch, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "malformed"));

    CHECK(snprintf(man, sizeof(man), "{\"identity\":%s}", id) < (int)sizeof(man));
    CHECK(expect_identity_fail(man, "{", "malformed") == 0);
    CHECK(snprintf(dup_id, sizeof(dup_id), "%s extra", id) < (int)sizeof(dup_id));
    CHECK(expect_identity_fail(man, dup_id, "trailing") == 0);
    CHECK(snprintf(dup_man, sizeof(dup_man), "{\"identity\":%s} extra", id)
          < (int)sizeof(dup_man));
    CHECK(expect_identity_fail(dup_man, id, "trailing") == 0);
    CHECK(expect_identity_fail("{\"schema_version\":1}", id, "identity") == 0);
    CHECK(snprintf(dup_man, sizeof(dup_man),
                   "{\"oracle_binary_sha256\":\"%s\",\"oracle_source_sha256\":\"%s\","
                   "\"schema_sha256\":\"%s\"}",
                   k_bin, k_src, k_sch)
          < (int)sizeof(dup_man));
    CHECK(expect_identity_fail(dup_man, id, "keys outside identity") == 0);
    CHECK(snprintf(dup_man, sizeof(dup_man),
                   "{\"oracle_binary_sha256\":\"%s\",\"identity\":%s}", k_bin, id)
          < (int)sizeof(dup_man));
    CHECK(expect_identity_fail(dup_man, id, "keys outside identity") == 0);
    CHECK(snprintf(dup_id, sizeof(dup_id), "{\"nested\":%s}", id) < (int)sizeof(dup_id));
    CHECK(expect_identity_fail(man, dup_id, "missing evidence") == 0);

    CHECK(snprintf(dup_man, sizeof(dup_man),
                   "{\"schema_version\":1,\"schema_version\":1,\"identity\":%s}", id)
          < (int)sizeof(dup_man));
    CHECK(expect_identity_fail(dup_man, id, "duplicate key") == 0);
    CHECK(snprintf(dup_man, sizeof(dup_man), "{\"identity\":%s,\"identity\":%s}", id,
                   id)
          < (int)sizeof(dup_man));
    CHECK(expect_identity_fail(dup_man, id, "duplicate key") == 0);
    CHECK(snprintf(dup_id, sizeof(dup_id),
                   "{\"oracle_binary_sha256\":\"%s\",\"oracle_binary_sha256\":\"%s\","
                   "\"oracle_source_sha256\":\"%s\",\"schema_sha256\":\"%s\"}",
                   k_bin, k_bin, k_src, k_sch)
          < (int)sizeof(dup_id));
    CHECK(snprintf(dup_man, sizeof(dup_man), "{\"identity\":%s}", dup_id)
          < (int)sizeof(dup_man));
    CHECK(expect_identity_fail(dup_man, id, "duplicate key") == 0);
    CHECK(snprintf(man, sizeof(man), "{\"identity\":%s}", id) < (int)sizeof(man));
    CHECK(expect_identity_fail(man, dup_id, "duplicate key") == 0);
    return 0;
}

static int test_sidecar_success_pass0(void)
{
    char outbuf[8192];
    char errbuf[8192];
    int rc;
    const char *body =
        "pass.id = 0\n"
        "oracle.binary_sha256 = 7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f\n"
        "oracle.source_sha256 = 881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95\n"
        "oracle.schema_sha256 = f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420\n"
        "oracle.rng_sidecar = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p000.json\n"
        "fixture.boundary_0 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b000\n"
        "fixture.boundary_1 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b001\n";
    CHECK(run_conf_body(body, outbuf, sizeof(outbuf), errbuf, sizeof(errbuf), &rc)
          == 0);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL sidecar success pass0 rc=%d err=%s\n", rc, errbuf);
        return 1;
    }
    CHECK(contains(outbuf, "PASS isolated [0,1)"));
    CHECK(!contains(outbuf, "prefix ["));
    CHECK(contains(outbuf, "oracle_rng_transcript_comparison=PASS"));
    CHECK(contains(outbuf, "oracle_rng_draw_count_comparison=PASS"));
    return 0;
}

static int test_p003_accept_success(void)
{
    char outbuf[8192];
    char errbuf[8192];
    int rc;
    const char *body =
        "pass.id = 3\n"
        "oracle.binary_sha256 = 7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f\n"
        "oracle.source_sha256 = 881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95\n"
        "oracle.schema_sha256 = f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420\n"
        "oracle.rng_sidecar = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p003.json\n"
        "fixture.boundary_0 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b000\n"
        "fixture.boundary_3 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b003\n"
        "fixture.boundary_4 = /home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b004\n";
    CHECK(run_conf_body(body, outbuf, sizeof(outbuf), errbuf, sizeof(errbuf), &rc)
          == 0);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL p003 accept rc=%d err=%s\n", rc, errbuf);
        return 1;
    }
    CHECK(contains(outbuf, "PASS isolated [3,4)"));
    CHECK(contains(outbuf, "oracle_rng_transcript_comparison=PASS"));
    CHECK(contains(outbuf, "oracle_rng_draw_count_comparison=PASS"));
    (void)k_b004_a;
    return 0;
}

static int expect_parse_fail(const char *json, const char *needle)
{
    tr_wg_accept_sidecar_t *side;
    char buf[2048];
    FILE *err;
    int rc;
    side = calloc(1, sizeof(*side));
    CHECK(side != NULL);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_sidecar_bytes(json, strlen(json), side, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_CONFIG) {
        fprintf(stderr, "FAIL expected malformed parse rc=%d json=%s err=%s\n", rc,
                json, buf);
        free(side);
        return 1;
    }
    if (needle && !contains(buf, needle)) {
        fprintf(stderr, "FAIL parse err missing '%s': %s\n", needle, buf);
        free(side);
        return 1;
    }
    free(side);
    return 0;
}

static int test_malformed_sidecar(void)
{
    CHECK(expect_parse_fail("", "malformed data") == 0);
    CHECK(expect_parse_fail("[]", "malformed data") == 0);
    CHECK(expect_parse_fail("{", "malformed data") == 0);
    CHECK(expect_parse_fail("{}", "malformed data") == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":2,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "schema_version")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":\"1\",\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "malformed data")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":0,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "block_calls")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"CBF29CE484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "malformed data")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce48422232\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "malformed data")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"extra\":1,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "malformed data")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "duplicate")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096.0,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "malformed data")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"gen\":{\"calls\":1,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "inconsistent evidence")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[{\"calls\":1,\"digest\":\"cbf29ce484222325\"}]},"
              "\"main\":{\"calls\":0,\"draws\":0,\"digest\":\"cbf29ce484222325\","
              "\"state\":\"cbf29ce484222325\",\"blocks\":[]}}",
              "inconsistent evidence")
          == 0);
    CHECK(expect_parse_fail("{\"schema_version\":1,}", "malformed data") == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"gen\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]},\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}} trailing",
              "trailing")
          == 0);
    CHECK(expect_parse_fail(
              "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"Reset\","
              "\"block_calls\":4096,\"gen\":{\"calls\":1,\"draws\":1,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[{\"calls\":1,\"calls\":1,\"digest\":\"cbf29ce484222325\"}]},"
              "\"main\":{\"calls\":0,\"draws\":0,"
              "\"digest\":\"cbf29ce484222325\",\"state\":\"cbf29ce484222325\","
              "\"blocks\":[]}}",
              "duplicate")
          == 0);
    return 0;
}

static int test_block_calls_and_overflow_parse(void)
{
    const char *repart =
        "{\"schema_version\":1,\"pass_id\":3,\"pass_name\":\"Ocean Sand\","
        "\"block_calls\":8192,"
        "\"gen\":{\"calls\":96015,\"draws\":96015,\"digest\":\"6696febd4ccafba0\","
        "\"state\":\"695f946f83e54464\",\"blocks\":["
        "{\"calls\":8192,\"digest\":\"aaaaaaaaaaaaaaaa\"},"
        "{\"calls\":8192,\"digest\":\"bbbbbbbbbbbbbbbb\"},"
        "{\"calls\":8192,\"digest\":\"cccccccccccccccc\"},"
        "{\"calls\":8192,\"digest\":\"dddddddddddddddd\"},"
        "{\"calls\":8192,\"digest\":\"eeeeeeeeeeeeeeee\"},"
        "{\"calls\":8192,\"digest\":\"ffffffffffffffff\"},"
        "{\"calls\":8192,\"digest\":\"1111111111111111\"},"
        "{\"calls\":8192,\"digest\":\"2222222222222222\"},"
        "{\"calls\":8192,\"digest\":\"3333333333333333\"},"
        "{\"calls\":8192,\"digest\":\"4444444444444444\"},"
        "{\"calls\":8192,\"digest\":\"5555555555555555\"},"
        "{\"calls\":5903,\"digest\":\"6666666666666666\"}]},"
        "\"main\":{\"calls\":0,\"draws\":0,\"digest\":\"cbf29ce484222325\","
        "\"state\":\"26de7dd5e150edda\",\"blocks\":[]}}";
    const char *u64p1 =
        "{\"schema_version\":1,\"pass_id\":3,\"pass_name\":\"Ocean Sand\","
        "\"block_calls\":4096,"
        "\"gen\":{\"calls\":18446744073709551616,\"draws\":0,"
        "\"digest\":\"cbf29ce484222325\",\"state\":\"26de7dd5e150edda\","
        "\"blocks\":[]},"
        "\"main\":{\"calls\":0,\"draws\":0,\"digest\":\"cbf29ce484222325\","
        "\"state\":\"26de7dd5e150edda\",\"blocks\":[]}}";
    const char *sum_ov =
        "{\"schema_version\":1,\"pass_id\":3,\"pass_name\":\"Ocean Sand\","
        "\"block_calls\":4096,"
        "\"gen\":{\"calls\":0,\"draws\":0,\"digest\":\"cbf29ce484222325\","
        "\"state\":\"26de7dd5e150edda\",\"blocks\":["
        "{\"calls\":18446744073709551615,\"digest\":\"cbf29ce484222325\"},"
        "{\"calls\":1,\"digest\":\"cbf29ce484222325\"}]},"
        "\"main\":{\"calls\":0,\"draws\":0,\"digest\":\"cbf29ce484222325\","
        "\"state\":\"26de7dd5e150edda\",\"blocks\":[]}}";
    char *many;
    size_t cap = 4u * 1024u * 1024u;
    size_t used = 0;
    int i;
    int w;
    tr_wg_accept_sidecar_t *side;
    char buf[2048];
    FILE *err;
    int rc;
    CHECK(expect_parse_fail(repart, "block_calls") == 0);
    CHECK(expect_parse_fail(u64p1, "malformed data") == 0);
    CHECK(expect_parse_fail(sum_ov, "overflow") == 0);
    many = malloc(cap);
    CHECK(many != NULL);
    w = snprintf(many, cap,
                 "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"X\","
                 "\"block_calls\":4096,\"gen\":{\"calls\":4097,\"draws\":4097,"
                 "\"digest\":\"cbf29ce484222325\",\"state\":\"26de7dd5e150edda\","
                 "\"blocks\":[");
    CHECK(w > 0);
    used = (size_t)w;
    for (i = 0; i < 4097; i++) {
        w = snprintf(many + used, cap - used,
                     "%s{\"calls\":1,\"digest\":\"cbf29ce484222325\"}",
                     i == 0 ? "" : ",");
        CHECK(w > 0 && used + (size_t)w < cap);
        used += (size_t)w;
    }
    w = snprintf(many + used, cap - used,
                 "]},\"main\":{\"calls\":0,\"draws\":0,"
                 "\"digest\":\"cbf29ce484222325\",\"state\":\"26de7dd5e150edda\","
                 "\"blocks\":[]}}");
    CHECK(w > 0);
    CHECK(expect_parse_fail(many, "full block.calls") == 0);

    w = snprintf(many, cap,
                 "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"X\","
                 "\"block_calls\":4096,\"gen\":{\"calls\":134217728,\"draws\":134217728,"
                 "\"digest\":\"cbf29ce484222325\",\"state\":\"26de7dd5e150edda\","
                 "\"blocks\":[");
    CHECK(w > 0);
    used = (size_t)w;
    for (i = 0; i < TR_WG_ACCEPT_SIDECAR_BLOCK_CAP; i++) {
        w = snprintf(many + used, cap - used,
                     "%s{\"calls\":4096,\"digest\":\"cbf29ce484222325\"}",
                     i == 0 ? "" : ",");
        CHECK(w > 0 && used + (size_t)w < cap);
        used += (size_t)w;
    }
    w = snprintf(many + used, cap - used,
                 "]},\"main\":{\"calls\":0,\"draws\":0,"
                 "\"digest\":\"cbf29ce484222325\",\"state\":\"26de7dd5e150edda\","
                 "\"blocks\":[]}}");
    CHECK(w > 0);
    side = calloc(1, sizeof(*side));
    CHECK(side != NULL);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_sidecar_bytes(many, strlen(many), side, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL cap-block sidecar parse rc=%d err=%s\n", rc, buf);
        free(side);
        free(many);
        return 1;
    }
    CHECK(side->gen.block_count == (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP);
    CHECK(side->gen.calls == 134217728ull);
    CHECK(side->gen.blocks[TR_WG_ACCEPT_SIDECAR_BLOCK_CAP - 1].calls == 4096);
    free(side);

    w = snprintf(many, cap,
                 "{\"schema_version\":1,\"pass_id\":0,\"pass_name\":\"X\","
                 "\"block_calls\":4096,\"gen\":{\"calls\":16385,\"draws\":16385,"
                 "\"digest\":\"cbf29ce484222325\",\"state\":\"26de7dd5e150edda\","
                 "\"blocks\":[");
    CHECK(w > 0);
    used = (size_t)w;
    for (i = 0; i < TR_WG_ACCEPT_SIDECAR_BLOCK_CAP + 1; i++) {
        w = snprintf(many + used, cap - used,
                     "%s{\"calls\":1,\"digest\":\"cbf29ce484222325\"}",
                     i == 0 ? "" : ",");
        CHECK(w > 0 && used + (size_t)w < cap);
        used += (size_t)w;
    }
    w = snprintf(many + used, cap - used,
                 "]},\"main\":{\"calls\":0,\"draws\":0,"
                 "\"digest\":\"cbf29ce484222325\",\"state\":\"26de7dd5e150edda\","
                 "\"blocks\":[]}}");
    CHECK(w > 0);
    CHECK(expect_parse_fail(many, "overflow") == 0);
    free(many);
    return 0;
}

static int check_p003_literals(const tr_wg_accept_sidecar_t *side)
{
    size_t i;
    CHECK(side->schema_version == 1);
    CHECK(side->pass_id == 3);
    CHECK(side->block_calls == (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS);
    CHECK(side->gen.calls == k_p003_gen_calls);
    CHECK(side->gen.draws == k_p003_gen_calls);
    CHECK(side->gen.digest == k_p003_gen_digest);
    CHECK(side->gen.state == k_p003_gen_state);
    CHECK(side->gen.block_count == 24);
    for (i = 0; i < 23; i++) {
        CHECK(side->gen.blocks[i].calls == 4096);
        CHECK(side->gen.blocks[i].digest == k_p003_block_digest[i]);
    }
    CHECK(side->gen.blocks[23].calls == 1807);
    CHECK(side->gen.blocks[23].digest == k_p003_final_block_digest);
    CHECK(k_p003_block_digest[23] == k_p003_final_block_digest);
    CHECK(side->main.calls == 0);
    CHECK(side->main.draws == 0);
    CHECK(side->main.digest == k_p003_main_digest);
    CHECK(side->main.state == k_p003_main_state);
    CHECK(side->main.block_count == 0);
    return 0;
}

static int test_real_sidecar_literals(void)
{
    tr_wg_accept_sidecar_t *side;
    char path[TR_WG_ACCEPT_PATH_CAP];
    char buf[2048];
    FILE *err;
    int rc;
    const char *zero =
        "{\"schema_version\":1,\"pass_id\":3,\"pass_name\":\"Ocean Sand\","
        "\"block_calls\":4096,"
        "\"gen\":{\"calls\":0,\"draws\":0,\"digest\":\"cbf29ce484222325\","
        "\"state\":\"26de7dd5e150edda\",\"blocks\":[]},"
        "\"main\":{\"calls\":0,\"draws\":0,\"digest\":\"cbf29ce484222325\","
        "\"state\":\"26de7dd5e150edda\",\"blocks\":[]}}";
    side = calloc(1, sizeof(*side));
    CHECK(side != NULL);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_sidecar_bytes(zero, strlen(zero), side, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL parse zero-call literal rc=%d err=%s\n", rc, buf);
        free(side);
        return 1;
    }
    CHECK(side->gen.calls == 0);
    CHECK(side->main.calls == 0);
    CHECK(side->gen.block_count == 0);
    CHECK(side->main.block_count == 0);
    CHECK(side->gen.digest == k_p003_main_digest);
    CHECK(side->main.digest == k_p003_main_digest);
    CHECK(side->main.state == k_p003_main_state);

    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    (void)snprintf(path, sizeof(path), "%s/p000.json", k_side_a);
    rc = tr_wg_accept_parse_sidecar(path, side, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL parse p000 rc=%d err=%s\n", rc, buf);
        free(side);
        return 1;
    }
    CHECK(side->schema_version == 1);
    CHECK(side->pass_id == 0);
    CHECK(side->block_calls == 4096);
    CHECK(side->gen.calls == 60);
    CHECK(side->gen.draws == 60);
    CHECK(side->gen.block_count == 1);
    CHECK(side->gen.blocks[0].calls == 60);
    CHECK(side->main.calls == 0);
    CHECK(side->main.draws == 0);
    CHECK(side->main.digest == k_p003_main_digest);
    CHECK(side->main.state == k_p003_main_state);
    CHECK(side->main.block_count == 0);

    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    (void)snprintf(path, sizeof(path), "%s/p007.json", k_side_a);
    rc = tr_wg_accept_parse_sidecar(path, side, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL parse p007 rc=%d err=%s\n", rc, buf);
        free(side);
        return 1;
    }
    CHECK(side->pass_id == 7);
    CHECK(side->block_calls == 4096);
    CHECK(side->gen.block_count == 2);
    CHECK(side->gen.blocks[0].calls == 4096);
    CHECK(side->gen.blocks[1].calls == 102);
    CHECK(side->gen.blocks[1].calls < (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS);

    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_sidecar(k_p003_path, side, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL parse p003 rc=%d err=%s\n", rc, buf);
        free(side);
        return 1;
    }
    if (check_p003_literals(side) != 0) {
        free(side);
        return 1;
    }
    free(side);
    return 0;
}

static int expect_compare_fail(tr_wg_accept_sidecar_t *side, tr_rng_stream_t *gen,
                               tr_rng_stream_t *main_s, int32_t pass_id,
                               const char *needle)
{
    char buf[2048];
    FILE *err;
    int rc;
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_compare_sidecar(side, gen, main_s, pass_id, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_FAIL) {
        fprintf(stderr, "FAIL expected compare FAIL rc=%d needle=%s err=%s\n", rc,
                needle, buf);
        return 1;
    }
    if (!contains(buf, needle)) {
        fprintf(stderr, "FAIL compare err missing '%s': %s\n", needle, buf);
        return 1;
    }
    return 0;
}

static int run_native_pass3(tr_worldgen_sim_t *sim, tr_rng_block_t *gen_blocks,
                            tr_rng_block_t *main_blocks)
{
    tr_worldgen_identity_t id;
    int rc;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(sim, &id);
    if (rc != TR_WG_OK)
        return -1;
    rc = tr_worldgen_load_boundary(sim, k_b003_a);
    if (rc != TR_WG_OK) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    sim->verify = false;
    (void)tr_rng_stream_set_verify(&sim->gen_rand, NULL, 0);
    (void)tr_rng_stream_set_verify(&sim->main_rand, NULL, 0);
    if (tr_rng_stream_set_blocks(&sim->gen_rand, gen_blocks,
                                 (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                 (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS)
            != 0
        || tr_rng_stream_set_blocks(&sim->main_rand, main_blocks,
                                    (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                    (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS)
               != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    rc = tr_worldgen_run_range(sim, 3, 4);
    if (rc != TR_WG_OK) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    return 0;
}

static int test_p003_native_and_mutations(void)
{
    tr_worldgen_sim_t sim;
    tr_rng_block_t *gen_blocks;
    tr_rng_block_t *main_blocks;
    tr_wg_accept_sidecar_t *side;
    char buf[2048];
    FILE *err;
    int rc;
    uint64_t saved;
    size_t saved_n;
    size_t i;
    gen_blocks = calloc((size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP, sizeof(*gen_blocks));
    main_blocks = calloc((size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP, sizeof(*main_blocks));
    side = calloc(1, sizeof(*side));
    CHECK(gen_blocks != NULL && main_blocks != NULL && side != NULL);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_sidecar(k_p003_path, side, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL parse p003 for native rc=%d err=%s\n", rc, buf);
        free(gen_blocks);
        free(main_blocks);
        free(side);
        return 1;
    }
    CHECK(check_p003_literals(side) == 0);
    if (run_native_pass3(&sim, gen_blocks, main_blocks) != 0) {
        fprintf(stderr, "FAIL native pass 3\n");
        free(gen_blocks);
        free(main_blocks);
        free(side);
        return 1;
    }
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_compare_sidecar(side, &sim.gen_rand, &sim.main_rand, 3, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL p003 compare rc=%d err=%s\n", rc, buf);
        tr_worldgen_sim_free(&sim);
        free(gen_blocks);
        free(main_blocks);
        free(side);
        return 1;
    }
    CHECK(sim.verify == false);
    CHECK(sim.gen_rand.verify == 1);
    CHECK(sim.main_rand.verify == 1);
    CHECK(sim.gen_rand.calls == NULL);
    CHECK(sim.main_rand.calls == NULL);
    CHECK(sim.gen_rand.call_cap == 0);
    CHECK(sim.main_rand.call_cap == 0);
    CHECK(sim.gen_rand.overflow == 0);
    CHECK(sim.main_rand.overflow == 0);
    CHECK(sim.gen_rand.block_calls == (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS);
    CHECK(sim.main_rand.block_calls == (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS);
    CHECK(sim.gen_rand.call_count == k_p003_gen_calls);
    CHECK(sim.gen_rand.draw_count == k_p003_gen_calls);
    CHECK(sim.gen_rand.oracle_digest == k_p003_gen_digest);
    CHECK(tr_rng_state_digest(&sim.gen_rand) == k_p003_gen_state);
    CHECK(sim.main_rand.call_count == 0);
    CHECK(sim.main_rand.oracle_digest == k_p003_main_digest);
    CHECK(tr_rng_state_digest(&sim.main_rand) == k_p003_main_state);
    for (i = 0; i < 24; i++) {
        uint64_t calls = 0;
        uint64_t digest = 0;
        if (i < sim.gen_rand.block_count) {
            calls = sim.gen_rand.blocks[i].calls;
            digest = sim.gen_rand.blocks[i].digest;
        } else {
            CHECK(i == sim.gen_rand.block_count);
            calls = sim.gen_rand.current_block_calls;
            digest = sim.gen_rand.block_digest;
        }
        CHECK(calls == side->gen.blocks[i].calls);
        CHECK(digest == k_p003_block_digest[i]);
    }

    saved = side->gen.calls;
    side->gen.calls++;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "gen.calls")
          == 0);
    side->gen.calls = saved;
    saved = side->gen.draws;
    side->gen.draws++;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "gen.draws")
          == 0);
    side->gen.draws = saved;
    saved = side->gen.digest;
    side->gen.digest ^= 1ull;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "gen.digest")
          == 0);
    side->gen.digest = saved;
    saved = side->gen.state;
    side->gen.state ^= 1ull;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "gen.state")
          == 0);
    side->gen.state = saved;
    saved = side->main.calls;
    side->main.calls++;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "main.calls")
          == 0);
    side->main.calls = saved;
    saved = side->main.draws;
    side->main.draws++;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "main.draws")
          == 0);
    side->main.draws = saved;
    saved = side->main.digest;
    side->main.digest ^= 1ull;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "main.digest")
          == 0);
    side->main.digest = saved;
    saved = side->main.state;
    side->main.state ^= 1ull;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "main.state")
          == 0);
    side->main.state = saved;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 4, "pass_id")
          == 0);

    saved = side->gen.blocks[0].digest;
    side->gen.blocks[0].digest ^= 1ull;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3,
                              "gen.block[0].digest")
          == 0);
    side->gen.blocks[0].digest = saved;
    saved = side->gen.blocks[23].digest;
    side->gen.blocks[23].digest ^= 1ull;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3,
                              "gen.block[23].digest")
          == 0);
    side->gen.blocks[23].digest = saved;
    saved = side->gen.blocks[23].calls;
    side->gen.blocks[23].calls = 1806;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3,
                              "gen.block[23].calls")
          == 0);
    side->gen.blocks[23].calls = saved;

    saved_n = side->gen.block_count;
    side->gen.block_count++;
    side->gen.blocks[24].calls = 1;
    side->gen.blocks[24].digest = 1;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "missing")
          == 0);
    side->gen.block_count = saved_n;
    side->gen.block_count--;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "extra") == 0);
    side->gen.block_count = saved_n;

    sim.gen_rand.overflow = 1;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "overflow")
          == 0);
    sim.gen_rand.overflow = 0;
    sim.gen_rand.block_overflow = 1;
    CHECK(expect_compare_fail(side, &sim.gen_rand, &sim.main_rand, 3, "overflow")
          == 0);
    sim.gen_rand.block_overflow = 0;
    CHECK(tr_wg_accept_compare_sidecar(side, &sim.gen_rand, &sim.main_rand, 3, NULL)
          == TR_WG_ACCEPT_OK);

    tr_worldgen_sim_free(&sim);
    free(gen_blocks);
    free(main_blocks);
    free(side);
    return 0;
}

static int test_zero_call_literal_compare(void)
{
    tr_rng_stream_t gen;
    tr_rng_stream_t main_s;
    tr_rng_block_t gen_blocks[4];
    tr_rng_block_t main_blocks[4];
    tr_wg_accept_sidecar_t *side;
    char buf[2048];
    FILE *err;
    int rc;
    const char *zero =
        "{\"schema_version\":1,\"pass_id\":3,\"pass_name\":\"Ocean Sand\","
        "\"block_calls\":4096,"
        "\"gen\":{\"calls\":0,\"draws\":0,\"digest\":\"cbf29ce484222325\","
        "\"state\":\"26de7dd5e150edda\",\"blocks\":[]},"
        "\"main\":{\"calls\":0,\"draws\":0,\"digest\":\"cbf29ce484222325\","
        "\"state\":\"26de7dd5e150edda\",\"blocks\":[]}}";
    side = calloc(1, sizeof(*side));
    CHECK(side != NULL);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_sidecar_bytes(zero, strlen(zero), side, err);
    if (rc != TR_WG_ACCEPT_OK) {
        fclose(err);
        fprintf(stderr, "FAIL zero literal parse rc=%d err=%s\n", rc, buf);
        free(side);
        return 1;
    }
    tr_rng_stream_init(&gen, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&main_s, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&gen, NULL, 0);
    (void)tr_rng_stream_set_verify(&main_s, NULL, 0);
    (void)tr_rng_stream_set_blocks(&gen, gen_blocks, 4,
                                   (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS);
    (void)tr_rng_stream_set_blocks(&main_s, main_blocks, 4,
                                   (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS);
    tr_rng_stream_seed(&gen, 12345);
    tr_rng_stream_seed(&main_s, 12345);
    rc = tr_wg_accept_compare_sidecar(side, &gen, &main_s, 3, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL zero-call literal compare rc=%d err=%s\n", rc, buf);
        free(side);
        return 1;
    }
    CHECK(side->gen.calls == 0);
    CHECK(side->main.calls == 0);
    free(side);
    return 0;
}

static int load_native_from_sidecar_stream(tr_rng_stream_t *s, tr_rng_block_t *buf,
                                           size_t cap, const tr_wg_accept_rng_stream_t *want,
                                           uint8_t stream_id)
{
    size_t i;
    size_t closed;
    tr_rng_stream_init(s, stream_id);
    if (tr_rng_stream_set_verify(s, NULL, 0) != 0)
        return -1;
    if (tr_rng_stream_set_blocks(s, buf, cap, (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS) != 0)
        return -1;
    s->call_count = want->calls;
    s->draw_count = want->draws;
    s->oracle_digest = want->digest;
    s->overflow = 0;
    s->block_overflow = 0;
    if (want->block_count == 0)
        return 0;
    closed = want->block_count;
    if (want->blocks[want->block_count - 1u].calls
        != (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS) {
        closed = want->block_count - 1u;
        s->current_block_calls = want->blocks[closed].calls;
        s->block_digest = want->blocks[closed].digest;
    }
    if (closed > cap)
        return -1;
    for (i = 0; i < closed; i++) {
        buf[i].calls = want->blocks[i].calls;
        buf[i].digest = want->blocks[i].digest;
    }
    s->block_count = closed;
    return 0;
}

static int check_p018_literals(const tr_wg_accept_sidecar_t *side)
{
    size_t i;
    CHECK(side->schema_version == 1);
    CHECK(side->pass_id == 18);
    CHECK(strcmp(side->pass_name, "Jungle") == 0);
    CHECK(side->block_calls == (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS);
    CHECK(side->gen.calls == k_p018_gen_calls);
    CHECK(side->gen.draws == k_p018_gen_calls);
    CHECK(side->gen.digest == k_p018_gen_digest);
    CHECK(side->gen.state == k_p018_gen_state);
    CHECK(side->gen.block_count == (size_t)k_p018_block_count);
    CHECK(k_p018_gen_calls
          == k_p018_full_blocks * (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS
                 + k_p018_partial_calls);
    CHECK(k_p018_block_count > 4096);
    CHECK(k_p018_gen_calls > (uint64_t)TR_WG_RNG_CALL_CAP);
    CHECK(side->gen.block_count > 4096);
    CHECK(side->gen.block_count <= (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP);
    for (i = 0; i < (size_t)k_p018_full_blocks; i++)
        CHECK(side->gen.blocks[i].calls == (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS);
    CHECK(side->gen.blocks[0].digest == k_p018_block0_digest);
    CHECK(side->gen.blocks[1].digest == k_p018_block1_digest);
    CHECK(side->gen.blocks[4095].digest == k_p018_block4095_digest);
    CHECK(side->gen.blocks[4096].digest == k_p018_block4096_digest);
    CHECK(side->gen.blocks[9045].digest == k_p018_block9045_digest);
    CHECK(side->gen.blocks[9046].calls == k_p018_partial_calls);
    CHECK(side->gen.blocks[9046].digest == k_p018_final_block_digest);
    CHECK(side->main.calls == 0);
    CHECK(side->main.draws == 0);
    CHECK(side->main.digest == k_p018_main_digest);
    CHECK(side->main.state == k_p018_main_state);
    CHECK(side->main.block_count == 0);
    return 0;
}

static int test_p018_parse_literals(void)
{
    tr_wg_accept_sidecar_t *side;
    char buf[2048];
    FILE *err;
    int rc;
    char *bytes = NULL;
    size_t n = 0;
    FILE *file;
    long size;
    side = calloc(1, sizeof(*side));
    CHECK(side != NULL);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_sidecar(k_p018_path, side, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL parse p018 rc=%d err=%s\n", rc, buf);
        free(side);
        return 1;
    }
    if (check_p018_literals(side) != 0) {
        free(side);
        return 1;
    }

    file = fopen(k_p018_path, "rb");
    CHECK(file != NULL);
    CHECK(fseek(file, 0, SEEK_END) == 0);
    size = ftell(file);
    CHECK(size > 200);
    CHECK(fseek(file, 0, SEEK_SET) == 0);
    bytes = malloc((size_t)size + 16u);
    CHECK(bytes != NULL);
    n = fread(bytes, 1, (size_t)size, file);
    fclose(file);
    CHECK(n == (size_t)size);
    bytes[n] = '\0';
    memcpy(buf, bytes, 200);
    buf[200] = '\0';
    CHECK(expect_parse_fail(buf, "malformed") == 0);
    memcpy(bytes + n, " extra", 7);
    CHECK(expect_parse_fail(bytes, "trailing") == 0);
    free(bytes);
    free(side);
    return 0;
}

static int test_p018_compare_blocks(void)
{
    tr_wg_accept_sidecar_t *side;
    tr_rng_stream_t gen;
    tr_rng_stream_t main_s;
    tr_rng_block_t *gen_blocks;
    tr_rng_block_t *main_blocks;
    char buf[2048];
    FILE *err;
    int rc;
    uint64_t saved;
    uint64_t saved_d;
    size_t saved_n;
    side = calloc(1, sizeof(*side));
    gen_blocks = calloc((size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP, sizeof(*gen_blocks));
    main_blocks = calloc((size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP, sizeof(*main_blocks));
    CHECK(side != NULL && gen_blocks != NULL && main_blocks != NULL);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_sidecar(k_p018_path, side, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL parse p018 for compare rc=%d err=%s\n", rc, buf);
        free(gen_blocks);
        free(main_blocks);
        free(side);
        return 1;
    }
    CHECK(check_p018_literals(side) == 0);
    CHECK(load_native_from_sidecar_stream(&gen, gen_blocks,
                                          (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                          &side->gen, (uint8_t)TR_RNG_STREAM_GEN)
          == 0);
    CHECK(load_native_from_sidecar_stream(&main_s, main_blocks,
                                          (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                          &side->main, (uint8_t)TR_RNG_STREAM_MAIN)
          == 0);
    CHECK(gen.calls == NULL);
    CHECK(gen.call_cap == 0);
    CHECK(gen.verify == 1);
    CHECK(gen.overflow == 0);
    CHECK(gen.call_count == k_p018_gen_calls);
    CHECK(gen.draw_count == k_p018_gen_calls);
    CHECK(gen.block_count == (size_t)k_p018_full_blocks);
    CHECK(gen.current_block_calls == k_p018_partial_calls);
    side->gen.state = tr_rng_state_digest(&gen);
    side->main.state = tr_rng_state_digest(&main_s);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_compare_sidecar(side, &gen, &main_s, 18, err);
    fclose(err);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL p018 aligned-state compare rc=%d err=%s\n", rc, buf);
        free(gen_blocks);
        free(main_blocks);
        free(side);
        return 1;
    }

    saved = side->gen.blocks[0].digest;
    side->gen.blocks[0].digest = side->gen.blocks[1].digest;
    side->gen.blocks[1].digest = saved;
    CHECK(expect_compare_fail(side, &gen, &main_s, 18, "gen.block[0].digest") == 0);
    side->gen.blocks[1].digest = side->gen.blocks[0].digest;
    side->gen.blocks[0].digest = saved;

    saved = side->gen.blocks[4095].digest;
    saved_d = side->gen.blocks[4096].digest;
    side->gen.blocks[4095].digest = saved_d;
    side->gen.blocks[4096].digest = saved;
    CHECK(expect_compare_fail(side, &gen, &main_s, 18, "gen.block[4095].digest")
          == 0);
    side->gen.blocks[4095].digest = saved;
    side->gen.blocks[4096].digest = saved_d;

    saved = side->gen.blocks[1].digest;
    side->gen.blocks[1].digest = side->gen.blocks[0].digest;
    CHECK(expect_compare_fail(side, &gen, &main_s, 18, "gen.block[1].digest") == 0);
    side->gen.blocks[1].digest = saved;

    saved_n = side->gen.block_count;
    side->gen.block_count++;
    side->gen.blocks[9047].calls = 1;
    side->gen.blocks[9047].digest = 1;
    CHECK(expect_compare_fail(side, &gen, &main_s, 18, "missing") == 0);
    side->gen.block_count = saved_n;
    side->gen.block_count--;
    CHECK(expect_compare_fail(side, &gen, &main_s, 18, "extra") == 0);
    side->gen.block_count = saved_n;

    saved = side->gen.blocks[9046].calls;
    side->gen.blocks[9046].calls = 3116;
    CHECK(expect_compare_fail(side, &gen, &main_s, 18, "gen.block[9046].calls")
          == 0);
    side->gen.blocks[9046].calls = saved;
    saved = side->gen.blocks[9046].digest;
    side->gen.blocks[9046].digest ^= 1ull;
    CHECK(expect_compare_fail(side, &gen, &main_s, 18, "gen.block[9046].digest")
          == 0);
    side->gen.blocks[9046].digest = saved;

    saved = gen_blocks[0].digest;
    gen_blocks[0].digest = gen_blocks[1].digest;
    gen_blocks[1].digest = saved;
    CHECK(expect_compare_fail(side, &gen, &main_s, 18, "gen.block[0].digest") == 0);
    gen_blocks[1].digest = gen_blocks[0].digest;
    gen_blocks[0].digest = saved;

    gen.overflow = 1;
    CHECK(expect_compare_fail(side, &gen, &main_s, 18, "overflow") == 0);
    gen.overflow = 0;
    CHECK(tr_wg_accept_compare_sidecar(side, &gen, &main_s, 18, NULL)
          == TR_WG_ACCEPT_OK);

    free(gen_blocks);
    free(main_blocks);
    free(side);
    return 0;
}

static int test_p018_calls_without_overflow(void)
{
    tr_rng_stream_t gen;
    tr_rng_block_t *blocks;
    uint64_t i;
    blocks = calloc((size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP, sizeof(*blocks));
    CHECK(blocks != NULL);
    tr_rng_stream_init(&gen, (uint8_t)TR_RNG_STREAM_GEN);
    CHECK(tr_rng_stream_set_verify(&gen, NULL, 0) == 0);
    CHECK(tr_rng_stream_set_blocks(&gen, blocks, (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                   (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS)
          == 0);
    tr_rng_stream_seed(&gen, 12345);
    for (i = 0; i < k_p018_gen_calls; i++)
        (void)tr_rng_next(&gen, 0);
    CHECK(gen.calls == NULL);
    CHECK(gen.call_cap == 0);
    CHECK(gen.verify == 1);
    CHECK(gen.overflow == 0);
    CHECK(gen.block_overflow == 0);
    CHECK(gen.call_count == k_p018_gen_calls);
    CHECK(gen.draw_count == k_p018_gen_calls);
    CHECK(gen.block_count == (size_t)k_p018_full_blocks);
    CHECK(gen.current_block_calls == k_p018_partial_calls);
    CHECK(gen.call_count > (uint64_t)TR_WG_RNG_CALL_CAP);
    CHECK(gen.block_count > 4096);
    free(blocks);
    return 0;
}

static int test_missing_sidecar_file(void)
{
    tr_wg_accept_sidecar_t *side;
    char buf[1024];
    FILE *err;
    int rc;
    side = calloc(1, sizeof(*side));
    CHECK(side != NULL);
    memset(buf, 0, sizeof(buf));
    err = fmemopen(buf, sizeof(buf), "w");
    CHECK(err != NULL);
    rc = tr_wg_accept_parse_sidecar(
        "/home/infatoshi/dev/luminite/out/hellstone/builder-acceptance/missing-sidecar.json",
        side, err);
    fclose(err);
    CHECK(rc == TR_WG_ACCEPT_CONFIG);
    CHECK(contains(buf, "missing evidence"));
    free(side);
    return 0;
}

int main(void)
{
    if (scratch_init() != 0)
        return 1;
    atexit(scratch_remove);
    if (test_unknown_key() != 0)
        return 1;
    if (test_validation_options() != 0)
        return 1;
    if (test_relative_path() != 0)
        return 1;
    if (test_relative_conf() != 0)
        return 1;
    if (test_missing_fixture() != 0)
        return 1;
    if (test_unsupported_pass() != 0)
        return 1;
    if (test_missing_boundary_15_sparse_42() != 0)
        return 1;
    if (test_missing_evidence() != 0)
        return 1;
    if (test_relative_sidecar() != 0)
        return 1;
    if (test_duplicate_oracle_key() != 0)
        return 1;
    if (test_malformed_sha256() != 0)
        return 1;
    if (test_single_pass_missing_sidecar() != 0)
        return 1;
    if (test_identity_mismatch() != 0)
        return 1;
    if (test_identity_json_adversarial() != 0)
        return 1;
    if (test_malformed_sidecar() != 0)
        return 1;
    if (test_block_calls_and_overflow_parse() != 0)
        return 1;
    if (test_real_sidecar_literals() != 0)
        return 1;
    if (test_zero_call_literal_compare() != 0)
        return 1;
    if (test_p003_native_and_mutations() != 0)
        return 1;
    if (test_p018_parse_literals() != 0)
        return 1;
    if (test_p018_compare_blocks() != 0)
        return 1;
    if (test_p018_calls_without_overflow() != 0)
        return 1;
    if (test_missing_sidecar_file() != 0)
        return 1;
    if (test_passing_current_case() != 0)
        return 1;
    if (test_sidecar_success_pass0() != 0)
        return 1;
    if (test_p003_accept_success() != 0)
        return 1;
    if (test_contiguous_pass_7() != 0)
        return 1;
    if (test_sparse_pass_42() != 0)
        return 1;
    puts("PASS worldgen_accept config rejection, contiguous prefix, sparse pass, "
         "identity, rng sidecar, and p018 site-free scaling");
    return 0;
}
