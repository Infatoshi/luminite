#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "worldgen_accept.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static const char *const k_b0 =
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b000";
static const char *const k_b1 =
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b001";
static const char *const k_b2 =
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b002";
static const char *const k_b3 =
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b003";
static const char *const k_b7 =
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b007";
static const char *const k_b8 =
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b008";
static const char *const k_b42 =
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b042";
static const char *const k_b43 =
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b043";

static const char *const k_tmp_dir =
    "/home/infatoshi/dev/luminite/out/hellstone/builder-acceptance";
static const char *const k_tmp_conf =
    "/home/infatoshi/dev/luminite/out/hellstone/builder-acceptance/accept-test.conf";

static int contains(const char *hay, const char *needle)
{
    return hay != NULL && needle != NULL && strstr(hay, needle) != NULL;
}

static int write_file(const char *path, const char *body)
{
    FILE *file;
    if (mkdir(k_tmp_dir, 0775) != 0) {
        struct stat st;
        if (stat(k_tmp_dir, &st) != 0 || !S_ISDIR(st.st_mode))
            return -1;
    }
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

static int set_range(tr_wg_accept_config_t *config, const char *start,
                     const char *end, FILE *err)
{
    if (tr_wg_accept_set_key(config, "pass.start", start, 0, err) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (tr_wg_accept_set_key(config, "pass.end", end, 0, err) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    return TR_WG_ACCEPT_OK;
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
    CHECK(tr_wg_accept_set_key(&config, "pass.id", "8", 0, err) == TR_WG_ACCEPT_OK);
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
    tr_wg_accept_config_t *config;
    char outbuf[8192];
    char errbuf[8192];
    FILE *out;
    FILE *err;
    int rc;
    const char *body =
        "pass.start = 0\n"
        "pass.end = 3\n"
        "fixture.boundary_0 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b000\n"
        "fixture.boundary_1 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b001\n"
        "fixture.boundary_2 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b002\n"
        "fixture.boundary_3 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b003\n";
    char *argv[4];

    CHECK(write_file(k_tmp_conf, body) == 0);
    config = calloc(1, sizeof(*config));
    CHECK(config != NULL);
    memset(outbuf, 0, sizeof(outbuf));
    memset(errbuf, 0, sizeof(errbuf));
    out = fmemopen(outbuf, sizeof(outbuf), "w+");
    err = fmemopen(errbuf, sizeof(errbuf), "w+");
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
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL passing current case rc=%d err=%s\n", rc, errbuf);
        free(config);
        return 1;
    }
    CHECK(contains(outbuf, "PASS isolated [0,3)"));
    CHECK(contains(outbuf, "native_rng"));
    CHECK(contains(outbuf, "oracle_rng_transcript_comparison=UNAVAILABLE"));
    CHECK(!contains(outbuf, "oracle_rng_transcript_comparison=PASS"));
    CHECK(!contains(errbuf, "oracle_rng_transcript_comparison=PASS"));
    free(config);
    (void)k_b1;
    (void)k_b2;
    return 0;
}

static int test_contiguous_pass_7(void)
{
    tr_wg_accept_config_t *config;
    char outbuf[8192];
    char errbuf[8192];
    FILE *out;
    FILE *err;
    int rc;
    const char *body =
        "pass.start = 7\n"
        "pass.end = 8\n"
        "fixture.boundary_0 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b000\n"
        "fixture.boundary_7 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b007\n"
        "fixture.boundary_8 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b008\n";
    char *argv[4];

    CHECK(write_file(k_tmp_conf, body) == 0);
    config = calloc(1, sizeof(*config));
    CHECK(config != NULL);
    memset(outbuf, 0, sizeof(outbuf));
    memset(errbuf, 0, sizeof(errbuf));
    out = fmemopen(outbuf, sizeof(outbuf), "w+");
    err = fmemopen(errbuf, sizeof(errbuf), "w+");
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
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL contiguous pass 7 rc=%d err=%s\n", rc, errbuf);
        free(config);
        return 1;
    }
    CHECK(contains(outbuf, "PASS isolated [7,8)"));
    CHECK(contains(outbuf, "PASS prefix [0,7)"));
    CHECK(contains(outbuf, "PASS prefix [0,8)"));
    CHECK(contains(outbuf, "native_rng"));
    CHECK(contains(outbuf, "oracle_rng_transcript_comparison=UNAVAILABLE"));
    CHECK(contains(outbuf, "oracle_rng_draw_count_comparison=UNAVAILABLE"));
    CHECK(!contains(outbuf, "prefix [0,42)"));
    CHECK(!contains(outbuf, "prefix [0,43)"));
    free(config);
    (void)k_b7;
    (void)k_b8;
    return 0;
}

static int test_sparse_pass_42(void)
{
    tr_wg_accept_config_t *config;
    char outbuf[8192];
    char errbuf[8192];
    FILE *out;
    FILE *err;
    int rc;
    const char *body =
        "pass.id = 42\n"
        "fixture.boundary_0 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b000\n"
        "fixture.boundary_8 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b008\n"
        "fixture.boundary_42 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b042\n"
        "fixture.boundary_43 = /home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b043\n";
    char *argv[4];

    CHECK(write_file(k_tmp_conf, body) == 0);
    config = calloc(1, sizeof(*config));
    CHECK(config != NULL);
    memset(outbuf, 0, sizeof(outbuf));
    memset(errbuf, 0, sizeof(errbuf));
    out = fmemopen(outbuf, sizeof(outbuf), "w+");
    err = fmemopen(errbuf, sizeof(errbuf), "w+");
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
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL sparse pass 42 rc=%d err=%s\n", rc, errbuf);
        free(config);
        return 1;
    }
    CHECK(contains(outbuf, "PASS isolated [42,43)"));
    CHECK(contains(outbuf, "PASS prefix [0,8)"));
    CHECK(!contains(outbuf, "prefix [0,42)"));
    CHECK(!contains(outbuf, "prefix [0,43)"));
    CHECK(contains(outbuf, "native_rng"));
    CHECK(contains(outbuf, "oracle_rng_transcript_comparison=UNAVAILABLE"));
    CHECK(contains(outbuf, "oracle_rng_draw_count_comparison=UNAVAILABLE"));
    free(config);
    (void)k_b42;
    (void)k_b43;
    return 0;
}

static int test_missing_boundary_8_sparse_42(void)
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

int main(void)
{
    if (test_unknown_key() != 0)
        return 1;
    if (test_relative_path() != 0)
        return 1;
    if (test_relative_conf() != 0)
        return 1;
    if (test_missing_fixture() != 0)
        return 1;
    if (test_unsupported_pass() != 0)
        return 1;
    if (test_missing_boundary_8_sparse_42() != 0)
        return 1;
    if (test_missing_evidence() != 0)
        return 1;
    if (test_passing_current_case() != 0)
        return 1;
    if (test_contiguous_pass_7() != 0)
        return 1;
    if (test_sparse_pass_42() != 0)
        return 1;
    puts("PASS worldgen_accept config rejection, contiguous prefix, and sparse pass");
    return 0;
}
