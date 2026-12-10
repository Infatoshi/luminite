/*
 * pack_atlas.c: Standalone C11 Terraria asset setup and LATL sprite atlas packer.
 *
 * Replaces pack_sprite_atlas.py and setup_assets.py with zero Python, Pillow,
 * or FreeType dependencies (links only -lz).
 *
 * Build:
 *   cc -std=c11 -O2 -Wall -Wextra -Werror csrc/render/pack_atlas.c -lz -o out/pack_atlas
 *
 * Usage:
 *   pack_atlas pack [ASSETS_DIR] [OUT]
 *   pack_atlas setup [--terraria DIR] [--extracted DIR] [--assets-dir DIR]
 *                    [--atlas-out PATH] [--town-json PATH] [--town-out PATH]
 *                    [--mode symlink|copy] [--skip-atlas]
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zlib.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* =========================================================================
 * Little-endian / big-endian helpers
 * ========================================================================= */

static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t rd_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void wr_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static void wr_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static void wr_le64(uint8_t *p, uint64_t v)
{
    int i;
    for (i = 0; i < 8; i++)
        p[i] = (uint8_t)((v >> (i * 8)) & 0xffu);
}

/* =========================================================================
 * Path & filesystem helpers
 * ========================================================================= */

static int path_is_dir(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static int path_is_file(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

static int path_is_symlink(const char *p)
{
    struct stat st;
    return lstat(p, &st) == 0 && S_ISLNK(st.st_mode);
}

static int path_exists_lstat(const char *p)
{
    struct stat st;
    return lstat(p, &st) == 0;
}

static int expand_user(const char *in, char *out, size_t out_sz)
{
    if (in[0] == '~' && (in[1] == '/' || in[1] == '\0')) {
        const char *home = getenv("HOME");
        if (!home)
            home = "";
        if (snprintf(out, out_sz, "%s%s", home, in + 1) >= (int)out_sz)
            return -1;
        return 0;
    }
    if (snprintf(out, out_sz, "%s", in) >= (int)out_sz)
        return -1;
    return 0;
}

static int join_path(char *out, size_t out_sz, const char *a, const char *b)
{
    size_t alen = strlen(a);
    if (alen == 0) {
        if (snprintf(out, out_sz, "%s", b) >= (int)out_sz)
            return -1;
        return 0;
    }
    if (a[alen - 1] == '/') {
        if (snprintf(out, out_sz, "%s%s", a, b) >= (int)out_sz)
            return -1;
    } else {
        if (snprintf(out, out_sz, "%s/%s", a, b) >= (int)out_sz)
            return -1;
    }
    return 0;
}

static int mkdir_p(const char *dir)
{
    char tmp[PATH_MAX];
    size_t len;
    char *p;

    if (!dir || !dir[0] || strcmp(dir, ".") == 0)
        return 0;
    len = strlen(dir);
    if (len >= sizeof(tmp))
        return -1;
    memcpy(tmp, dir, len + 1);
    if (len > 1 && tmp[len - 1] == '/')
        tmp[len - 1] = '\0';

    for (p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
                return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
        return -1;
    return 0;
}

static int mkdir_parent(const char *path)
{
    char tmp[PATH_MAX];
    char *slash;
    if (strlen(path) >= sizeof(tmp))
        return -1;
    strcpy(tmp, path);
    slash = strrchr(tmp, '/');
    if (!slash || slash == tmp)
        return 0;
    *slash = '\0';
    return mkdir_p(tmp);
}

static int copy_file(const char *src, const char *dst)
{
    int in_fd = open(src, O_RDONLY);
    int out_fd;
    uint8_t buf[65536];
    ssize_t n;
    struct stat st;

    if (in_fd < 0)
        return -1;
    if (fstat(in_fd, &st) != 0) {
        close(in_fd);
        return -1;
    }
    if (mkdir_parent(dst) != 0) {
        close(in_fd);
        return -1;
    }
    out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
    if (out_fd < 0) {
        close(in_fd);
        return -1;
    }
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(out_fd, buf + off, (size_t)(n - off));
            if (w <= 0) {
                close(in_fd);
                close(out_fd);
                return -1;
            }
            off += w;
        }
    }
    close(in_fd);
    if (close(out_fd) != 0 || n < 0)
        return -1;
    return 0;
}

static int same_realpath(const char *a, const char *b)
{
    char ra[PATH_MAX];
    char rb[PATH_MAX];
    if (!realpath(a, ra) || !realpath(b, rb))
        return 0;
    return strcmp(ra, rb) == 0;
}

static int ends_with_str(const char *s, const char *suffix)
{
    size_t slen = strlen(s);
    size_t xlen = strlen(suffix);
    if (slen < xlen)
        return 0;
    return memcmp(s + slen - xlen, suffix, xlen) == 0;
}

/* =========================================================================
 * Pure C PNG decoder (zlib inflate) -> RGBA8
 * Supports:
 *   - Color types: 0 (gray), 2 (RGB), 3 (indexed + PLTE + tRNS),
 *                  4 (gray+alpha), 6 (RGBA)
 *   - Bit depths: 1, 2, 4, 8, 16 (downsampled to 8-bit via >> 8)
 *   - Interlace: 0 (none) and 1 (Adam7)
 *   - Filters: 0 (None), 1 (Sub), 2 (Up), 3 (Average), 4 (Paeth)
 * ========================================================================= */

typedef struct {
    uint16_t w;
    uint16_t h;
    uint8_t *rgba; /* w * h * 4 bytes */
} png_image_t;

static uint8_t paeth_predictor(int a, int b, int c)
{
    int p = a + b - c;
    int pa = abs(p - a);
    int pb = abs(p - b);
    int pc = abs(p - c);
    if (pa <= pb && pa <= pc)
        return (uint8_t)a;
    if (pb <= pc)
        return (uint8_t)b;
    return (uint8_t)c;
}

static int png_unfilter_row(uint8_t ftype, uint8_t *cur, const uint8_t *prev,
                            size_t row_bytes, size_t bpp)
{
    size_t i;
    switch (ftype) {
    case 0:
        return 0;
    case 1:
        for (i = bpp; i < row_bytes; i++)
            cur[i] = (uint8_t)(cur[i] + cur[i - bpp]);
        return 0;
    case 2:
        if (prev) {
            for (i = 0; i < row_bytes; i++)
                cur[i] = (uint8_t)(cur[i] + prev[i]);
        }
        return 0;
    case 3:
        for (i = 0; i < row_bytes; i++) {
            int a = (i >= bpp) ? cur[i - bpp] : 0;
            int b = prev ? prev[i] : 0;
            cur[i] = (uint8_t)(cur[i] + ((a + b) >> 1));
        }
        return 0;
    case 4:
        for (i = 0; i < row_bytes; i++) {
            int a = (i >= bpp) ? cur[i - bpp] : 0;
            int b = prev ? prev[i] : 0;
            int c = (prev && i >= bpp) ? prev[i - bpp] : 0;
            cur[i] = (uint8_t)(cur[i] + paeth_predictor(a, b, c));
        }
        return 0;
    default:
        return -1;
    }
}

static uint32_t read_subbyte(const uint8_t *row, size_t x, int bit_depth)
{
    size_t bit_idx = x * (size_t)bit_depth;
    uint8_t byte = row[bit_idx >> 3];
    int shift = 8 - bit_depth - (int)(bit_idx & 7u);
    uint32_t mask = (1u << bit_depth) - 1u;
    return (byte >> shift) & mask;
}

static void png_decode_row_to_rgba(const uint8_t *row, uint32_t pw,
                                   int color_type, int bit_depth,
                                   const uint8_t plte[256][3], int plte_len,
                                   const uint8_t trns_alpha[256],
                                   int has_trns, uint16_t trns_r,
                                   uint16_t trns_g, uint16_t trns_b,
                                   uint8_t *dst_rgba, uint32_t x0, uint32_t dx,
                                   uint32_t y, uint32_t full_w)
{
    uint32_t px;
    uint8_t *row_out = dst_rgba + (size_t)y * (size_t)full_w * 4u;

    for (px = 0; px < pw; px++) {
        uint8_t *out = row_out + (size_t)(x0 + px * dx) * 4u;
        uint8_t r = 0, g = 0, b = 0, a = 255;

        if (color_type == 6) {
            if (bit_depth == 8) {
                const uint8_t *p = row + (size_t)px * 4u;
                r = p[0]; g = p[1]; b = p[2]; a = p[3];
            } else { /* 16 */
                const uint8_t *p = row + (size_t)px * 8u;
                r = p[0]; g = p[2]; b = p[4]; a = p[6];
            }
        } else if (color_type == 2) {
            if (bit_depth == 8) {
                const uint8_t *p = row + (size_t)px * 3u;
                r = p[0]; g = p[1]; b = p[2];
                if (has_trns && r == trns_r && g == trns_g && b == trns_b)
                    a = 0;
            } else { /* 16 */
                const uint8_t *p = row + (size_t)px * 6u;
                uint16_t r16 = rd_be16(p);
                uint16_t g16 = rd_be16(p + 2);
                uint16_t b16 = rd_be16(p + 4);
                r = (uint8_t)(r16 >> 8);
                g = (uint8_t)(g16 >> 8);
                b = (uint8_t)(b16 >> 8);
                if (has_trns && r16 == trns_r && g16 == trns_g && b16 == trns_b)
                    a = 0;
            }
        } else if (color_type == 3) {
            uint32_t idx = (bit_depth == 8) ? row[px] : read_subbyte(row, px, bit_depth);
            if ((int)idx < plte_len) {
                r = plte[idx][0];
                g = plte[idx][1];
                b = plte[idx][2];
                a = trns_alpha[idx];
            } else {
                r = g = b = 0;
                a = 255;
            }
        } else if (color_type == 4) {
            if (bit_depth == 8) {
                const uint8_t *p = row + (size_t)px * 2u;
                r = g = b = p[0];
                a = p[1];
            } else { /* 16 */
                const uint8_t *p = row + (size_t)px * 4u;
                r = g = b = p[0];
                a = p[2];
            }
        } else { /* color_type == 0 */
            if (bit_depth == 8) {
                uint8_t v = row[px];
                r = g = b = v;
                if (has_trns && v == trns_r)
                    a = 0;
            } else if (bit_depth == 16) {
                uint16_t v16 = rd_be16(row + (size_t)px * 2u);
                r = g = b = (uint8_t)(v16 >> 8);
                if (has_trns && v16 == trns_r)
                    a = 0;
            } else {
                uint32_t v = read_subbyte(row, px, bit_depth);
                uint32_t maxv = (1u << bit_depth) - 1u;
                uint8_t scaled = (uint8_t)((v * 255u) / maxv);
                r = g = b = scaled;
                if (has_trns && v == trns_r)
                    a = 0;
            }
        }

        out[0] = r;
        out[1] = g;
        out[2] = b;
        out[3] = a;
    }
}

static int read_entire_file(const char *path, uint8_t **out_buf, size_t *out_len)
{
    FILE *fp = fopen(path, "rb");
    struct stat st;
    uint8_t *buf;
    size_t sz;

    if (!fp)
        return -1;
    if (fstat(fileno(fp), &st) != 0 || st.st_size < 0) {
        fclose(fp);
        return -1;
    }
    sz = (size_t)st.st_size;
    buf = (uint8_t *)malloc(sz ? sz : 1);
    if (!buf) {
        fclose(fp);
        return -1;
    }
    if (sz > 0 && fread(buf, 1, sz, fp) != sz) {
        free(buf);
        fclose(fp);
        return -1;
    }
    fclose(fp);
    *out_buf = buf;
    *out_len = sz;
    return 0;
}

static int png_decode_file(const char *path, png_image_t *img)
{
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    uint8_t *file_buf = NULL;
    size_t file_len = 0;
    size_t pos = 8;

    int seen_ihdr = 0;
    uint32_t w = 0, h = 0;
    int bit_depth = 0, color_type = 0, interlace = 0;

    uint8_t plte[256][3];
    int plte_len = 0;
    uint8_t trns_alpha[256];
    int has_trns = 0;
    uint16_t trns_r = 0, trns_g = 0, trns_b = 0;

    uint8_t *idat = NULL;
    size_t idat_len = 0, idat_cap = 0;

    int channels = 0;
    size_t bpp = 0;
    size_t raw_size = 0;
    uint8_t *raw = NULL;
    uint8_t *rgba = NULL;
    z_stream zs;
    int zret;

    memset(img, 0, sizeof(*img));
    memset(plte, 0, sizeof(plte));
    memset(trns_alpha, 255, sizeof(trns_alpha));

    if (read_entire_file(path, &file_buf, &file_len) != 0) {
        fprintf(stderr, "png: cannot read %s\n", path);
        return -1;
    }
    if (file_len < 8 || memcmp(file_buf, sig, 8) != 0) {
        fprintf(stderr, "png: bad signature in %s\n", path);
        free(file_buf);
        return -1;
    }

    while (pos + 12 <= file_len) {
        uint32_t clen = rd_be32(file_buf + pos);
        const uint8_t *ctype = file_buf + pos + 4;
        const uint8_t *cdata = file_buf + pos + 8;
        if (pos + 12u + (size_t)clen > file_len) {
            fprintf(stderr, "png: truncated chunk in %s\n", path);
            goto fail;
        }
        if (memcmp(ctype, "IHDR", 4) == 0) {
            if (clen != 13 || seen_ihdr) {
                fprintf(stderr, "png: invalid IHDR in %s\n", path);
                goto fail;
            }
            w = rd_be32(cdata);
            h = rd_be32(cdata + 4);
            bit_depth = cdata[8];
            color_type = cdata[9];
            if (cdata[10] != 0 || cdata[11] != 0 || cdata[12] > 1) {
                fprintf(stderr, "png: unsupported IHDR flags in %s\n", path);
                goto fail;
            }
            interlace = cdata[12];
            seen_ihdr = 1;
        } else if (memcmp(ctype, "PLTE", 4) == 0) {
            if (clen % 3 != 0 || clen > 768) {
                fprintf(stderr, "png: invalid PLTE in %s\n", path);
                goto fail;
            }
            plte_len = (int)(clen / 3);
            for (int i = 0; i < plte_len; i++) {
                plte[i][0] = cdata[i * 3];
                plte[i][1] = cdata[i * 3 + 1];
                plte[i][2] = cdata[i * 3 + 2];
            }
        } else if (memcmp(ctype, "tRNS", 4) == 0) {
            has_trns = 1;
            if (color_type == 3) {
                uint32_t n = clen < 256 ? clen : 256;
                memcpy(trns_alpha, cdata, n);
            } else if (color_type == 0 && clen >= 2) {
                trns_r = rd_be16(cdata);
            } else if (color_type == 2 && clen >= 6) {
                trns_r = rd_be16(cdata);
                trns_g = rd_be16(cdata + 2);
                trns_b = rd_be16(cdata + 4);
            }
        } else if (memcmp(ctype, "IDAT", 4) == 0) {
            if (clen > 0) {
                if (idat_len + clen > idat_cap) {
                    size_t ncap = idat_cap ? idat_cap * 2 : 4096;
                    while (ncap < idat_len + clen)
                        ncap *= 2;
                    uint8_t *nbuf = (uint8_t *)realloc(idat, ncap);
                    if (!nbuf)
                        goto fail;
                    idat = nbuf;
                    idat_cap = ncap;
                }
                memcpy(idat + idat_len, cdata, clen);
                idat_len += clen;
            }
        } else if (memcmp(ctype, "IEND", 4) == 0) {
            break;
        }
        pos += 12u + (size_t)clen;
    }

    if (!seen_ihdr || w == 0 || h == 0 || w > 65535 || h > 65535 || !idat) {
        fprintf(stderr, "png: missing IHDR/IDAT or invalid dims in %s\n", path);
        goto fail;
    }

    switch (color_type) {
    case 0:
        channels = 1;
        if (bit_depth != 1 && bit_depth != 2 && bit_depth != 4 &&
            bit_depth != 8 && bit_depth != 16)
            goto fail;
        break;
    case 2:
        channels = 3;
        if (bit_depth != 8 && bit_depth != 16)
            goto fail;
        break;
    case 3:
        channels = 1;
        if (bit_depth != 1 && bit_depth != 2 && bit_depth != 4 && bit_depth != 8)
            goto fail;
        break;
    case 4:
        channels = 2;
        if (bit_depth != 8 && bit_depth != 16)
            goto fail;
        break;
    case 6:
        channels = 4;
        if (bit_depth != 8 && bit_depth != 16)
            goto fail;
        break;
    default:
        fprintf(stderr, "png: unsupported color_type=%d in %s\n", color_type, path);
        goto fail;
    }

    bpp = (size_t)((channels * bit_depth + 7) / 8);
    if (bpp < 1)
        bpp = 1;

    if (interlace == 0) {
        size_t row_bytes = ((size_t)w * (size_t)channels * (size_t)bit_depth + 7u) / 8u;
        raw_size = (size_t)h * (1u + row_bytes);
    } else {
        static const uint32_t x0[7] = {0, 4, 0, 2, 0, 1, 0};
        static const uint32_t y0[7] = {0, 0, 4, 0, 2, 0, 1};
        static const uint32_t dx[7] = {8, 8, 4, 4, 2, 2, 1};
        static const uint32_t dy[7] = {8, 8, 8, 4, 4, 2, 2};
        raw_size = 0;
        for (int p = 0; p < 7; p++) {
            uint32_t pw = (w > x0[p]) ? (w - x0[p] + dx[p] - 1) / dx[p] : 0;
            uint32_t ph = (h > y0[p]) ? (h - y0[p] + dy[p] - 1) / dy[p] : 0;
            if (pw > 0 && ph > 0) {
                size_t rb = ((size_t)pw * (size_t)channels * (size_t)bit_depth + 7u) / 8u;
                raw_size += (size_t)ph * (1u + rb);
            }
        }
    }

    raw = (uint8_t *)malloc(raw_size ? raw_size : 1);
    if (!raw)
        goto fail;

    memset(&zs, 0, sizeof(zs));
    if (inflateInit(&zs) != Z_OK)
        goto fail;
    zs.next_in = idat;
    zs.avail_in = (uInt)idat_len;
    zs.next_out = raw;
    zs.avail_out = (uInt)raw_size;

    /* Handle buffers > 4GB safely if ever needed, though PNGs are much smaller */
    zret = inflate(&zs, Z_FINISH);
    if (zret != Z_STREAM_END && !(zret == Z_OK && zs.avail_out == 0)) {
        inflateEnd(&zs);
        fprintf(stderr, "png: zlib inflate failed (%d) in %s\n", zret, path);
        goto fail;
    }
    inflateEnd(&zs);

    rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    if (!rgba)
        goto fail;

    if (interlace == 0) {
        size_t row_bytes = ((size_t)w * (size_t)channels * (size_t)bit_depth + 7u) / 8u;
        const uint8_t *prev = NULL;
        for (uint32_t y = 0; y < h; y++) {
            uint8_t *line = raw + (size_t)y * (1u + row_bytes);
            if (png_unfilter_row(line[0], line + 1, prev, row_bytes, bpp) != 0) {
                fprintf(stderr, "png: bad filter %u in %s\n", line[0], path);
                goto fail;
            }
            png_decode_row_to_rgba(line + 1, w, color_type, bit_depth,
                                   plte, plte_len, trns_alpha, has_trns,
                                   trns_r, trns_g, trns_b,
                                   rgba, 0, 1, y, w);
            prev = line + 1;
        }
    } else {
        static const uint32_t x0[7] = {0, 4, 0, 2, 0, 1, 0};
        static const uint32_t y0[7] = {0, 0, 4, 0, 2, 0, 1};
        static const uint32_t dx[7] = {8, 8, 4, 4, 2, 2, 1};
        static const uint32_t dy[7] = {8, 8, 8, 4, 4, 2, 2};
        size_t off = 0;
        for (int p = 0; p < 7; p++) {
            uint32_t pw = (w > x0[p]) ? (w - x0[p] + dx[p] - 1) / dx[p] : 0;
            uint32_t ph = (h > y0[p]) ? (h - y0[p] + dy[p] - 1) / dy[p] : 0;
            if (pw == 0 || ph == 0)
                continue;
            size_t rb = ((size_t)pw * (size_t)channels * (size_t)bit_depth + 7u) / 8u;
            const uint8_t *prev = NULL;
            for (uint32_t py = 0; py < ph; py++) {
                uint8_t *line = raw + off;
                off += 1u + rb;
                if (png_unfilter_row(line[0], line + 1, prev, rb, bpp) != 0) {
                    fprintf(stderr, "png: bad adam7 filter %u in %s\n", line[0], path);
                    goto fail;
                }
                png_decode_row_to_rgba(line + 1, pw, color_type, bit_depth,
                                       plte, plte_len, trns_alpha, has_trns,
                                       trns_r, trns_g, trns_b,
                                       rgba, x0[p], dx[p], y0[p] + py * dy[p], w);
                prev = line + 1;
            }
        }
    }

    free(raw);
    free(idat);
    free(file_buf);
    img->w = (uint16_t)w;
    img->h = (uint16_t)h;
    img->rgba = rgba;
    return 0;

fail:
    free(rgba);
    free(raw);
    free(idat);
    free(file_buf);
    return -1;
}

/* =========================================================================
 * Built-in 8x8 ASCII bitmap font (ASCII 32..126, MSB = leftmost pixel)
 * ========================================================================= */

static const uint8_t k_font8x8[95][8] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, /* 32 ' ' */
    {0x18, 0x3C, 0x3C, 0x18, 0x18, 0x00, 0x18, 0x00}, /* 33 '!' */
    {0x6C, 0x6C, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00}, /* 34 '"' */
    {0x6C, 0x6C, 0xFE, 0x6C, 0xFE, 0x6C, 0x6C, 0x00}, /* 35 '#' */
    {0x18, 0x7E, 0xC0, 0x7C, 0x06, 0xFC, 0x18, 0x00}, /* 36 '$' */
    {0x00, 0xC6, 0xCC, 0x18, 0x30, 0x66, 0xC6, 0x00}, /* 37 '%' */
    {0x38, 0x6C, 0x38, 0x76, 0xDC, 0xCC, 0x76, 0x00}, /* 38 '&' */
    {0x30, 0x30, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00}, /* 39 ''' */
    {0x18, 0x30, 0x60, 0x60, 0x60, 0x30, 0x18, 0x00}, /* 40 '(' */
    {0x60, 0x30, 0x18, 0x18, 0x18, 0x30, 0x60, 0x00}, /* 41 ')' */
    {0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00}, /* 42 '*' */
    {0x00, 0x18, 0x18, 0x7E, 0x18, 0x18, 0x00, 0x00}, /* 43 '+' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x30}, /* 44 ',' */
    {0x00, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x00, 0x00}, /* 45 '-' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x00}, /* 46 '.' */
    {0x06, 0x0C, 0x18, 0x30, 0x60, 0xC0, 0x80, 0x00}, /* 47 '/' */
    {0x7C, 0xC6, 0xCE, 0xDE, 0xF6, 0xE6, 0x7C, 0x00}, /* 48 '0' */
    {0x18, 0x38, 0x18, 0x18, 0x18, 0x18, 0x7E, 0x00}, /* 49 '1' */
    {0x7C, 0xC6, 0x06, 0x1C, 0x30, 0x66, 0xFE, 0x00}, /* 50 '2' */
    {0x7C, 0xC6, 0x06, 0x3C, 0x06, 0xC6, 0x7C, 0x00}, /* 51 '3' */
    {0x1C, 0x3C, 0x6C, 0xCC, 0xFE, 0x0C, 0x1E, 0x00}, /* 52 '4' */
    {0xFE, 0xC0, 0xFC, 0x06, 0x06, 0xC6, 0x7C, 0x00}, /* 53 '5' */
    {0x38, 0x60, 0xC0, 0xFC, 0xC6, 0xC6, 0x7C, 0x00}, /* 54 '6' */
    {0xFE, 0xC6, 0x0C, 0x18, 0x30, 0x30, 0x30, 0x00}, /* 55 '7' */
    {0x7C, 0xC6, 0xC6, 0x7C, 0xC6, 0xC6, 0x7C, 0x00}, /* 56 '8' */
    {0x7C, 0xC6, 0xC6, 0x7E, 0x06, 0x0C, 0x78, 0x00}, /* 57 '9' */
    {0x00, 0x18, 0x18, 0x00, 0x00, 0x18, 0x18, 0x00}, /* 58 ':' */
    {0x00, 0x18, 0x18, 0x00, 0x00, 0x18, 0x18, 0x30}, /* 59 ';' */
    {0x0C, 0x18, 0x30, 0x60, 0x30, 0x18, 0x0C, 0x00}, /* 60 '<' */
    {0x00, 0x00, 0x7E, 0x00, 0x00, 0x7E, 0x00, 0x00}, /* 61 '=' */
    {0x60, 0x30, 0x18, 0x0C, 0x18, 0x30, 0x60, 0x00}, /* 62 '>' */
    {0x7C, 0xC6, 0x0C, 0x18, 0x18, 0x00, 0x18, 0x00}, /* 63 '?' */
    {0x7C, 0xC6, 0xDE, 0xDE, 0xDE, 0xC0, 0x78, 0x00}, /* 64 '@' */
    {0x38, 0x6C, 0xC6, 0xFE, 0xC6, 0xC6, 0xC6, 0x00}, /* 65 'A' */
    {0xFC, 0x66, 0x66, 0x7C, 0x66, 0x66, 0xFC, 0x00}, /* 66 'B' */
    {0x3C, 0x66, 0xC0, 0xC0, 0xC0, 0x66, 0x3C, 0x00}, /* 67 'C' */
    {0xF8, 0x6C, 0x66, 0x66, 0x66, 0x6C, 0xF8, 0x00}, /* 68 'D' */
    {0xFE, 0x62, 0x68, 0x78, 0x68, 0x62, 0xFE, 0x00}, /* 69 'E' */
    {0xFE, 0x62, 0x68, 0x78, 0x68, 0x60, 0xF0, 0x00}, /* 70 'F' */
    {0x3C, 0x66, 0xC0, 0xC0, 0xCE, 0x66, 0x3E, 0x00}, /* 71 'G' */
    {0xC6, 0xC6, 0xC6, 0xFE, 0xC6, 0xC6, 0xC6, 0x00}, /* 72 'H' */
    {0x3C, 0x18, 0x18, 0x18, 0x18, 0x18, 0x3C, 0x00}, /* 73 'I' */
    {0x1E, 0x0C, 0x0C, 0x0C, 0xCC, 0xCC, 0x78, 0x00}, /* 74 'J' */
    {0xE6, 0x66, 0x6C, 0x78, 0x6C, 0x66, 0xE6, 0x00}, /* 75 'K' */
    {0xF0, 0x60, 0x60, 0x60, 0x62, 0x66, 0xFE, 0x00}, /* 76 'L' */
    {0xC6, 0xEE, 0xFE, 0xFE, 0xD6, 0xC6, 0xC6, 0x00}, /* 77 'M' */
    {0xC6, 0xE6, 0xF6, 0xDE, 0xCE, 0xC6, 0xC6, 0x00}, /* 78 'N' */
    {0x7C, 0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0x7C, 0x00}, /* 79 'O' */
    {0xFC, 0x66, 0x66, 0x7C, 0x60, 0x60, 0xF0, 0x00}, /* 80 'P' */
    {0x7C, 0xC6, 0xC6, 0xC6, 0xD6, 0xDE, 0x7C, 0x0E}, /* 81 'Q' */
    {0xFC, 0x66, 0x66, 0x7C, 0x6C, 0x66, 0xE6, 0x00}, /* 82 'R' */
    {0x7C, 0xC6, 0x60, 0x38, 0x0C, 0xC6, 0x7C, 0x00}, /* 83 'S' */
    {0x7E, 0x5A, 0x18, 0x18, 0x18, 0x18, 0x3C, 0x00}, /* 84 'T' */
    {0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0x7C, 0x00}, /* 85 'U' */
    {0xC6, 0xC6, 0xC6, 0xC6, 0x6C, 0x38, 0x10, 0x00}, /* 86 'V' */
    {0xC6, 0xC6, 0xC6, 0xD6, 0xFE, 0xEE, 0xC6, 0x00}, /* 87 'W' */
    {0xC6, 0xC6, 0x6C, 0x38, 0x6C, 0xC6, 0xC6, 0x00}, /* 88 'X' */
    {0x66, 0x66, 0x66, 0x3C, 0x18, 0x18, 0x3C, 0x00}, /* 89 'Y' */
    {0xFE, 0xC6, 0x8C, 0x18, 0x32, 0x66, 0xFE, 0x00}, /* 90 'Z' */
    {0x3C, 0x30, 0x30, 0x30, 0x30, 0x30, 0x3C, 0x00}, /* 91 '[' */
    {0xC0, 0x60, 0x30, 0x18, 0x0C, 0x06, 0x02, 0x00}, /* 92 '\' */
    {0x3C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x3C, 0x00}, /* 93 ']' */
    {0x10, 0x38, 0x6C, 0xC6, 0x00, 0x00, 0x00, 0x00}, /* 94 '^' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF}, /* 95 '_' */
    {0x30, 0x18, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00}, /* 96 '`' */
    {0x00, 0x00, 0x78, 0x0C, 0x7C, 0xCC, 0x76, 0x00}, /* 97 'a' */
    {0xE0, 0x60, 0x7C, 0x66, 0x66, 0x66, 0xDC, 0x00}, /* 98 'b' */
    {0x00, 0x00, 0x7C, 0xC6, 0xC0, 0xC6, 0x7C, 0x00}, /* 99 'c' */
    {0x1C, 0x0C, 0x7C, 0xCC, 0xCC, 0xCC, 0x76, 0x00}, /* 100 'd' */
    {0x00, 0x00, 0x7C, 0xC6, 0xFE, 0xC0, 0x7C, 0x00}, /* 101 'e' */
    {0x38, 0x6C, 0x60, 0xF0, 0x60, 0x60, 0xF0, 0x00}, /* 102 'f' */
    {0x00, 0x00, 0x76, 0xCC, 0xCC, 0x7C, 0x0C, 0xF8}, /* 103 'g' */
    {0xE0, 0x60, 0x6C, 0x76, 0x66, 0x66, 0xE6, 0x00}, /* 104 'h' */
    {0x18, 0x00, 0x38, 0x18, 0x18, 0x18, 0x3C, 0x00}, /* 105 'i' */
    {0x06, 0x00, 0x0E, 0x06, 0x06, 0x66, 0x66, 0x3C}, /* 106 'j' */
    {0xE0, 0x60, 0x66, 0x6C, 0x78, 0x6C, 0xE6, 0x00}, /* 107 'k' */
    {0x38, 0x18, 0x18, 0x18, 0x18, 0x18, 0x3C, 0x00}, /* 108 'l' */
    {0x00, 0x00, 0xEC, 0xFE, 0xD6, 0xD6, 0xC6, 0x00}, /* 109 'm' */
    {0x00, 0x00, 0xDC, 0x66, 0x66, 0x66, 0x66, 0x00}, /* 110 'n' */
    {0x00, 0x00, 0x7C, 0xC6, 0xC6, 0xC6, 0x7C, 0x00}, /* 111 'o' */
    {0x00, 0x00, 0xDC, 0x66, 0x66, 0x7C, 0x60, 0xF0}, /* 112 'p' */
    {0x00, 0x00, 0x76, 0xCC, 0xCC, 0x7C, 0x0C, 0x1E}, /* 113 'q' */
    {0x00, 0x00, 0xDC, 0x76, 0x60, 0x60, 0xF0, 0x00}, /* 114 'r' */
    {0x00, 0x00, 0x7C, 0xC0, 0x7C, 0x06, 0xFC, 0x00}, /* 115 's' */
    {0x30, 0x30, 0x7C, 0x30, 0x30, 0x34, 0x18, 0x00}, /* 116 't' */
    {0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0x76, 0x00}, /* 117 'u' */
    {0x00, 0x00, 0xC6, 0xC6, 0xC6, 0x6C, 0x38, 0x00}, /* 118 'v' */
    {0x00, 0x00, 0xC6, 0xD6, 0xD6, 0xFE, 0x6C, 0x00}, /* 119 'w' */
    {0x00, 0x00, 0xC6, 0x6C, 0x38, 0x6C, 0xC6, 0x00}, /* 120 'x' */
    {0x00, 0x00, 0xC6, 0xC6, 0xC6, 0x7E, 0x06, 0xFC}, /* 121 'y' */
    {0x00, 0x00, 0xFE, 0x8C, 0x18, 0x32, 0xFE, 0x00}, /* 122 'z' */
    {0x0E, 0x18, 0x18, 0x70, 0x18, 0x18, 0x0E, 0x00}, /* 123 '{' */
    {0x18, 0x18, 0x18, 0x00, 0x18, 0x18, 0x18, 0x00}, /* 124 '|' */
    {0x70, 0x18, 0x18, 0x0E, 0x18, 0x18, 0x70, 0x00}, /* 125 '}' */
    {0x76, 0xDC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, /* 126 '~' */
};

static int render_glyph(int px, int code, png_image_t *out)
{
    /* Cell dimensions proportional to px with 1-col spacing between glyphs. */
    int w = (px * 3 + 2) / 4;
    int h = px + (px + 4) / 8;
    int ink_w;
    int ink_h = px;
    int y_off;
    uint8_t *rgba;
    const uint8_t *bm = k_font8x8[code - 32];

    if (w < 4)
        w = 4;
    ink_w = w - (w >= 8 ? 1 : 0);
    if (ink_w < 3)
        ink_w = w;
    y_off = (h - ink_h) / 2;

    rgba = (uint8_t *)calloc((size_t)w * (size_t)h, 4u);
    if (!rgba)
        return -1;

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            p[0] = 255;
            p[1] = 255;
            p[2] = 255;
            p[3] = 0;

            if (x >= ink_w || y < y_off || y >= y_off + ink_h)
                continue;

            /* 4x4 supersampled lookup into the 8x8 bitmap for clean scaling. */
            int hits = 0;
            for (int sy = 0; sy < 4; sy++) {
                int gy = (((y - y_off) * 4 + sy) * 8) / (ink_h * 4);
                if (gy < 0) gy = 0;
                if (gy > 7) gy = 7;
                uint8_t row_bits = bm[gy];
                for (int sx = 0; sx < 4; sx++) {
                    int gx = ((x * 4 + sx) * 8) / (ink_w * 4);
                    if (gx < 0) gx = 0;
                    if (gx > 7) gx = 7;
                    if (row_bits & (0x80u >> gx))
                        hits++;
                }
            }
            p[3] = (uint8_t)((hits * 255 + 8) / 16);
        }
    }

    out->w = (uint16_t)w;
    out->h = (uint16_t)h;
    out->rgba = rgba;
    return 0;
}

/* =========================================================================
 * Sprite filename filter & key remapping (exact match to pack_sprite_atlas.py)
 * ========================================================================= */

static int all_digits(const char *s, size_t n, int require_nonempty)
{
    size_t i;
    if (require_nonempty && n == 0)
        return 0;
    for (i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9')
            return 0;
    }
    return 1;
}

static int match_prefix_digits(const char *stem, size_t slen,
                               const char *prefix, int require_nonempty)
{
    size_t plen = strlen(prefix);
    if (slen < plen)
        return 0;
    if (memcmp(stem, prefix, plen) != 0)
        return 0;
    return all_digits(stem + plen, slen - plen, require_nonempty);
}

static int match_exact_stem(const char *stem, size_t slen, const char *lit)
{
    size_t llen = strlen(lit);
    return slen == llen && memcmp(stem, lit, llen) == 0;
}

static int match_sprite_rel(const char *rel)
{
    static const char *const k_exact[] = {
        "Dust", "Heart", "Heart2", "Mana", "Sun",
        "Extra_39", "Extra_58", "WallOfFlesh", "WallOfFlesh_Eye", "Wires",
    };
    static const char *const k_plus[] = {
        "Tiles_", "Wall_", "NPC_", "Projectile_", "Item_", "Gore_",
        "Player_0_", "Player_Hair_", "Armor_Head_", "Armor_Legs_",
        "Armor/Armor_", "Tree_Tops_", "Tree_Branches_", "Liquid_",
        "Moon_", "Background_", "Backgrounds/Underworld ",
        "NPC_Head_Boss_", "Flame_",
    };
    static const char *const k_star[] = {
        "Inventory_Back", "Chain",
    };

    size_t len = strlen(rel);
    size_t slen;
    size_t i;

    if (len < 5 || memcmp(rel + len - 4, ".png", 4) != 0)
        return 0;
    slen = len - 4;

    for (i = 0; i < sizeof(k_exact) / sizeof(k_exact[0]); i++) {
        if (match_exact_stem(rel, slen, k_exact[i]))
            return 1;
    }
    for (i = 0; i < sizeof(k_plus) / sizeof(k_plus[0]); i++) {
        if (match_prefix_digits(rel, slen, k_plus[i], 1))
            return 1;
    }
    for (i = 0; i < sizeof(k_star) / sizeof(k_star[0]); i++) {
        if (match_prefix_digits(rel, slen, k_star[i], 0))
            return 1;
    }
    return 0;
}

static void make_sprite_key(const char *rel, char *out, size_t out_sz)
{
    size_t slen = strlen(rel) - 4; /* strip .png */
    if (slen >= 12 && memcmp(rel, "Armor/Armor_", 12) == 0) {
        snprintf(out, out_sz, "Armor_Body_%.*s", (int)(slen - 12), rel + 12);
    } else if (slen >= 23 && memcmp(rel, "Backgrounds/Underworld ", 23) == 0) {
        snprintf(out, out_sz, "Underworld_%.*s", (int)(slen - 23), rel + 23);
    } else {
        snprintf(out, out_sz, "%.*s", (int)slen, rel);
    }
}

/* =========================================================================
 * Recursive directory collector
 * ========================================================================= */

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} str_vec_t;

static int str_vec_push(str_vec_t *v, const char *s)
{
    if (v->count == v->cap) {
        size_t ncap = v->cap ? v->cap * 2 : 256;
        char **nitems = (char **)realloc(v->items, ncap * sizeof(char *));
        if (!nitems)
            return -1;
        v->items = nitems;
        v->cap = ncap;
    }
    v->items[v->count] = strdup(s);
    if (!v->items[v->count])
        return -1;
    v->count++;
    return 0;
}

static void str_vec_free(str_vec_t *v)
{
    for (size_t i = 0; i < v->count; i++)
        free(v->items[i]);
    free(v->items);
    v->items = NULL;
    v->count = v->cap = 0;
}

static int cmp_str_ptr(const void *a, const void *b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static int walk_sprites(const char *root_dir, const char *rel_dir, str_vec_t *out)
{
    char full_dir[PATH_MAX];
    DIR *dp;
    struct dirent *de;

    if (rel_dir[0] == '\0') {
        if (snprintf(full_dir, sizeof(full_dir), "%s", root_dir) >= (int)sizeof(full_dir))
            return -1;
    } else {
        if (join_path(full_dir, sizeof(full_dir), root_dir, rel_dir) != 0)
            return -1;
    }

    dp = opendir(full_dir);
    if (!dp) {
        fprintf(stderr, "pack: cannot open directory %s: %s\n", full_dir, strerror(errno));
        return -1;
    }

    while ((de = readdir(dp)) != NULL) {
        char child_rel[PATH_MAX];
        char child_full[PATH_MAX];
        struct stat lst, st;

        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        if (rel_dir[0] == '\0') {
            if (snprintf(child_rel, sizeof(child_rel), "%s", de->d_name) >= (int)sizeof(child_rel))
                continue;
        } else {
            if (join_path(child_rel, sizeof(child_rel), rel_dir, de->d_name) != 0)
                continue;
        }
        if (join_path(child_full, sizeof(child_full), root_dir, child_rel) != 0)
            continue;

        if (lstat(child_full, &lst) != 0)
            continue;
        if (S_ISDIR(lst.st_mode)) {
            if (walk_sprites(root_dir, child_rel, out) != 0) {
                closedir(dp);
                return -1;
            }
        } else {
            /* Include regular files and symlinks to regular files. */
            if (stat(child_full, &st) == 0 && S_ISREG(st.st_mode)) {
                if (match_sprite_rel(child_rel)) {
                    if (str_vec_push(out, child_rel) != 0) {
                        closedir(dp);
                        return -1;
                    }
                }
            }
        }
    }

    closedir(dp);
    return 0;
}

/* =========================================================================
 * LATL v1 packer
 * ========================================================================= */

static void compute_avg_rgba(const uint8_t *rgba, uint16_t w, uint16_t h, uint8_t avg[4])
{
    uint64_t sr = 0, sg = 0, sb = 0, cnt = 0;
    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; i++) {
        const uint8_t *p = rgba + i * 4u;
        if (p[3] > 128) {
            sr += p[0];
            sg += p[1];
            sb += p[2];
            cnt++;
        }
    }
    if (cnt > 0) {
        avg[0] = (uint8_t)(sr / cnt);
        avg[1] = (uint8_t)(sg / cnt);
        avg[2] = (uint8_t)(sb / cnt);
        avg[3] = 255;
    } else {
        avg[0] = 0;
        avg[1] = 0;
        avg[2] = 0;
        avg[3] = 255;
    }
}

static void pack_entry_record(uint8_t rec[64], const char *name,
                              uint16_t w, uint16_t h, const uint8_t avg[4],
                              uint64_t blob_off)
{
    size_t nlen = strlen(name);
    if (nlen > 47)
        nlen = 47;
    memset(rec, 0, 64);
    memcpy(rec, name, nlen);
    wr_le16(rec + 48, w);
    wr_le16(rec + 50, h);
    memcpy(rec + 52, avg, 4);
    wr_le64(rec + 56, blob_off);
}

static int cmd_pack_impl(const char *assets_dir, const char *out_path, uint64_t *out_bytes)
{
    static const int k_glyph_sizes[5] = {9, 10, 16, 28, 44};
    char resolved_src[PATH_MAX];
    char tmp_path[PATH_MAX];
    str_vec_t rels = {0};
    uint32_t n_sprites, n_glyphs = 475, total_entries;
    size_t header_len;
    uint8_t *header = NULL;
    FILE *fp = NULL;
    uint64_t blob_off = 0;
    uint32_t idx = 0;

    if (!realpath(assets_dir, resolved_src)) {
        fprintf(stderr, "pack: cannot resolve %s: %s\n", assets_dir, strerror(errno));
        return -1;
    }
    if (!path_is_dir(resolved_src)) {
        fprintf(stderr, "pack: not a directory: %s\n", resolved_src);
        return -1;
    }

    if (walk_sprites(resolved_src, "", &rels) != 0) {
        str_vec_free(&rels);
        return -1;
    }
    qsort(rels.items, rels.count, sizeof(char *), cmp_str_ptr);

    n_sprites = (uint32_t)rels.count;
    total_entries = n_sprites + n_glyphs;
    header_len = 12u + (size_t)total_entries * 64u;

    header = (uint8_t *)calloc(1, header_len);
    if (!header) {
        str_vec_free(&rels);
        return -1;
    }
    memcpy(header, "LATL", 4);
    wr_le32(header + 4, 1u);
    wr_le32(header + 8, total_entries);

    if (mkdir_parent(out_path) != 0) {
        fprintf(stderr, "pack: cannot create parent dir for %s: %s\n", out_path, strerror(errno));
        goto fail;
    }
    if (snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", out_path) >= (int)sizeof(tmp_path)) {
        fprintf(stderr, "pack: output path too long\n");
        goto fail;
    }
    fp = fopen(tmp_path, "wb");
    if (!fp) {
        fprintf(stderr, "pack: cannot open %s: %s\n", tmp_path, strerror(errno));
        goto fail;
    }

    /* Reserve space for header + entry table; stream pixel blobs sequentially. */
    if (fwrite(header, 1, header_len, fp) != header_len) {
        fprintf(stderr, "pack: write header placeholder failed\n");
        goto fail;
    }

    for (uint32_t i = 0; i < n_sprites; i++) {
        char full_png[PATH_MAX];
        char key[64];
        png_image_t im;
        uint8_t avg[4];
        size_t nbytes;

        if (join_path(full_png, sizeof(full_png), resolved_src, rels.items[i]) != 0)
            goto fail;
        if (png_decode_file(full_png, &im) != 0)
            goto fail;

        make_sprite_key(rels.items[i], key, sizeof(key));
        compute_avg_rgba(im.rgba, im.w, im.h, avg);
        pack_entry_record(header + 12u + (size_t)idx * 64u, key, im.w, im.h, avg, blob_off);

        nbytes = (size_t)im.w * (size_t)im.h * 4u;
        if (fwrite(im.rgba, 1, nbytes, fp) != nbytes) {
            free(im.rgba);
            fprintf(stderr, "pack: write failed for %s\n", key);
            goto fail;
        }
        free(im.rgba);
        blob_off += (uint64_t)nbytes;
        idx++;
    }

    for (int s = 0; s < 5; s++) {
        int px = k_glyph_sizes[s];
        for (int code = 32; code < 127; code++) {
            char key[32];
            png_image_t im;
            uint8_t avg[4];
            size_t nbytes;

            if (render_glyph(px, code, &im) != 0)
                goto fail;
            snprintf(key, sizeof(key), "glyph%d_%d", px, code);
            compute_avg_rgba(im.rgba, im.w, im.h, avg);
            pack_entry_record(header + 12u + (size_t)idx * 64u, key, im.w, im.h, avg, blob_off);

            nbytes = (size_t)im.w * (size_t)im.h * 4u;
            if (fwrite(im.rgba, 1, nbytes, fp) != nbytes) {
                free(im.rgba);
                fprintf(stderr, "pack: write failed for %s\n", key);
                goto fail;
            }
            free(im.rgba);
            blob_off += (uint64_t)nbytes;
            idx++;
        }
    }

    if (fseek(fp, 0, SEEK_SET) != 0 || fwrite(header, 1, header_len, fp) != header_len) {
        fprintf(stderr, "pack: failed to write final header\n");
        goto fail;
    }
    if (fclose(fp) != 0) {
        fp = NULL;
        fprintf(stderr, "pack: fclose failed: %s\n", strerror(errno));
        goto fail;
    }
    fp = NULL;

    if (rename(tmp_path, out_path) != 0) {
        fprintf(stderr, "pack: rename %s -> %s failed: %s\n", tmp_path, out_path, strerror(errno));
        goto fail;
    }

    if (out_bytes)
        *out_bytes = (uint64_t)header_len + blob_off;

    printf("packed entries=%u (sprites=%u glyphs=%u) bytes=%llu -> %s\n",
           total_entries, n_sprites, n_glyphs,
           (unsigned long long)((uint64_t)header_len + blob_off), out_path);

    free(header);
    str_vec_free(&rels);
    return 0;

fail:
    if (fp)
        fclose(fp);
    unlink(tmp_path);
    free(header);
    str_vec_free(&rels);
    return -1;
}

/* =========================================================================
 * setup subcommand (port of setup_assets.py)
 * ========================================================================= */

static int dir_has_ext_file(const char *dir, const char *ext)
{
    DIR *dp = opendir(dir);
    struct dirent *de;
    if (!dp)
        return 0;
    while ((de = readdir(dp)) != NULL) {
        if (ends_with_str(de->d_name, ext)) {
            closedir(dp);
            return 1;
        }
    }
    closedir(dp);
    return 0;
}

static int find_extracted_source(const char *explicit_dir, const char *root,
                                 char *out, size_t out_sz)
{
    char cands[4][PATH_MAX];
    int n = 0;
    const char *env_root = getenv("LUMINITE_ROOT");
    const char *home = getenv("HOME");

    if (explicit_dir && explicit_dir[0]) {
        if (expand_user(explicit_dir, cands[n], sizeof(cands[n])) == 0)
            n++;
    }
    if (env_root && env_root[0]) {
        if (snprintf(cands[n], sizeof(cands[n]), "%s/out/cs/assets", env_root) < (int)sizeof(cands[n]))
            n++;
    }
    if (snprintf(cands[n], sizeof(cands[n]), "%s/out/cs/assets", root) < (int)sizeof(cands[n]))
        n++;
    if (home && home[0]) {
        if (snprintf(cands[n], sizeof(cands[n]), "%s/dev/luminite/out/cs/assets", home) < (int)sizeof(cands[n]))
            n++;
    }

    for (int i = 0; i < n; i++) {
        char img[PATH_MAX];
        if (join_path(img, sizeof(img), cands[i], "Images") == 0 && path_is_dir(img)) {
            if (snprintf(out, out_sz, "%s", cands[i]) < (int)out_sz)
                return 0;
        }
    }
    return -1;
}

static int find_terraria_content(const char *explicit_dir, char *out, size_t out_sz)
{
    char cands[8][PATH_MAX];
    int n = 0;
    const char *home = getenv("HOME");

    if (explicit_dir && explicit_dir[0]) {
        char exp[PATH_MAX];
        if (expand_user(explicit_dir, exp, sizeof(exp)) == 0) {
            if (join_path(cands[n], sizeof(cands[n]), exp, "Content") == 0)
                n++;
            if (snprintf(cands[n], sizeof(cands[n]), "%s", exp) < (int)sizeof(cands[n]))
                n++;
        }
    }
    if (snprintf(cands[n], PATH_MAX, "/data/games/Terraria/terraria/Content") < PATH_MAX)
        n++;
    if (home && home[0]) {
        if (join_path(cands[n], PATH_MAX, home, ".local/share/Steam/steamapps/common/Terraria/Content") == 0)
            n++;
        if (join_path(cands[n], PATH_MAX, home, ".steam/steam/steamapps/common/Terraria/Content") == 0)
            n++;
        if (join_path(cands[n], PATH_MAX, home,
                      "Library/Application Support/Steam/steamapps/common/Terraria/Terraria.app/Contents/Resources/Content") == 0)
            n++;
    }

    for (int i = 0; i < n; i++) {
        char img[PATH_MAX];
        if (join_path(img, sizeof(img), cands[i], "Images") == 0 &&
            path_is_dir(img) && dir_has_ext_file(img, ".xnb")) {
            if (snprintf(out, out_sz, "%s", cands[i]) < (int)out_sz)
                return 0;
        }
    }
    return -1;
}

static int find_town_json(const char *explicit_path, const char *root,
                          char *out, size_t out_sz)
{
    char cands[8][PATH_MAX];
    int n = 0;
    const char *env_root = getenv("LUMINITE_ROOT");
    const char *home = getenv("HOME");
    static const char *const k_tmod =
        "cs/tModLoader/src/tModLoader/Terraria/Localization/Content/en-US/Town.json";

    if (explicit_path && explicit_path[0]) {
        if (expand_user(explicit_path, cands[n], sizeof(cands[n])) == 0)
            n++;
    }
    if (env_root && env_root[0]) {
        if (join_path(cands[n], PATH_MAX, env_root, "out/Town.json") == 0)
            n++;
        if (join_path(cands[n], PATH_MAX, env_root, k_tmod) == 0)
            n++;
    }
    if (join_path(cands[n], PATH_MAX, root, "out/Town.json") == 0)
        n++;
    if (join_path(cands[n], PATH_MAX, root, k_tmod) == 0)
        n++;
    if (home && home[0]) {
        if (join_path(cands[n], PATH_MAX, home, "dev/luminite/out/Town.json") == 0)
            n++;
        if (join_path(cands[n], PATH_MAX, home, "dev/luminite/cs/tModLoader/src/tModLoader/Terraria/Localization/Content/en-US/Town.json") == 0)
            n++;
    }

    for (int i = 0; i < n; i++) {
        if (path_is_file(cands[i])) {
            if (snprintf(out, out_sz, "%s", cands[i]) < (int)out_sz)
                return 0;
        }
    }
    return -1;
}

static int which_in_path(const char *cmd)
{
    const char *path_env = getenv("PATH");
    char *copy, *tok, *save = NULL;
    if (!path_env)
        return 0;
    copy = strdup(path_env);
    if (!copy)
        return 0;
    for (tok = strtok_r(copy, ":", &save); tok; tok = strtok_r(NULL, ":", &save)) {
        char full[PATH_MAX];
        if (join_path(full, sizeof(full), tok, cmd) == 0 && access(full, X_OK) == 0) {
            free(copy);
            return 1;
        }
    }
    free(copy);
    return 0;
}

static int unpack_xnb_with_dotnet(const char *content_dir, const char *out_dir, const char *root)
{
    char cands[6][PATH_MAX];
    int n = 0;
    const char *env_root = getenv("LUMINITE_ROOT");
    const char *home = getenv("HOME");
    const char *proj = NULL;
    pid_t pid;
    int status = 0;

    if (join_path(cands[n], PATH_MAX, root, "oracle/bootstrap/tools/XnbDump") == 0)
        n++;
    if (env_root && env_root[0]) {
        if (join_path(cands[n], PATH_MAX, env_root, "oracle/bootstrap/tools/XnbDump") == 0)
            n++;
    }
    if (home && home[0]) {
        if (join_path(cands[n], PATH_MAX, home, "dev/luminite/oracle/bootstrap/tools/XnbDump") == 0)
            n++;
    }
    if (join_path(cands[n], PATH_MAX, root, "cs/tools/XnbDump") == 0)
        n++;
    if (env_root && env_root[0]) {
        if (join_path(cands[n], PATH_MAX, env_root, "cs/tools/XnbDump") == 0)
            n++;
    }
    if (home && home[0]) {
        if (join_path(cands[n], PATH_MAX, home, "dev/luminite/cs/tools/XnbDump") == 0)
            n++;
    }

    for (int i = 0; i < n; i++) {
        if (path_is_dir(cands[i])) {
            proj = cands[i];
            break;
        }
    }
    if (!proj) {
        fprintf(stderr, "error: oracle/bootstrap/tools/XnbDump not found; pass --extracted DIR with unpacked Images/ and Sounds/\n");
        return -1;
    }
    if (!which_in_path("dotnet")) {
        fprintf(stderr, "error: dotnet not installed; cannot run XnbDump on .xnb files\n");
        return -1;
    }
    if (mkdir_p(out_dir) != 0) {
        fprintf(stderr, "error: cannot create %s: %s\n", out_dir, strerror(errno));
        return -1;
    }

    pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        char *argv[] = {
            "dotnet", "run", "--project", (char *)proj, "-c", "Release",
            "--", (char *)content_dir, (char *)out_dir, NULL
        };
        execvp("dotnet", argv);
        _exit(127);
    }
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "error: dotnet XnbDump failed\n");
        return -1;
    }
    return 0;
}

static int count_ext_recursive(const char *dir, const char *ext)
{
    DIR *dp = opendir(dir);
    struct dirent *de;
    int count = 0;
    if (!dp)
        return 0;
    while ((de = readdir(dp)) != NULL) {
        char child[PATH_MAX];
        struct stat st;
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        if (join_path(child, sizeof(child), dir, de->d_name) != 0)
            continue;
        if (lstat(child, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            count += count_ext_recursive(child, ext);
        } else if (stat(child, &st) == 0 && S_ISREG(st.st_mode)) {
            if (ends_with_str(de->d_name, ext))
                count++;
        }
    }
    closedir(dp);
    return count;
}

static int populate_tree_walk(const char *src_root, const char *dst_root,
                              const char *rel_dir, const char *ext, int is_symlink_mode)
{
    char src_dir[PATH_MAX];
    DIR *dp;
    struct dirent *de;
    int count = 0;

    if (rel_dir[0] == '\0')
        snprintf(src_dir, sizeof(src_dir), "%s", src_root);
    else if (join_path(src_dir, sizeof(src_dir), src_root, rel_dir) != 0)
        return -1;

    dp = opendir(src_dir);
    if (!dp)
        return -1;

    while ((de = readdir(dp)) != NULL) {
        char child_rel[PATH_MAX];
        char src_child[PATH_MAX];
        char dst_child[PATH_MAX];
        struct stat lst, st;

        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        if (rel_dir[0] == '\0')
            snprintf(child_rel, sizeof(child_rel), "%s", de->d_name);
        else if (join_path(child_rel, sizeof(child_rel), rel_dir, de->d_name) != 0)
            continue;

        if (join_path(src_child, sizeof(src_child), src_root, child_rel) != 0)
            continue;
        if (lstat(src_child, &lst) != 0)
            continue;

        if (S_ISDIR(lst.st_mode)) {
            int sub = populate_tree_walk(src_root, dst_root, child_rel, ext, is_symlink_mode);
            if (sub < 0) {
                closedir(dp);
                return -1;
            }
            count += sub;
            continue;
        }
        if (stat(src_child, &st) != 0 || !S_ISREG(st.st_mode) || !ends_with_str(de->d_name, ext))
            continue;

        if (join_path(dst_child, sizeof(dst_child), dst_root, child_rel) != 0)
            continue;
        if (mkdir_parent(dst_child) != 0) {
            closedir(dp);
            return -1;
        }

        if (is_symlink_mode) {
            char src_real[PATH_MAX];
            if (!realpath(src_child, src_real)) {
                closedir(dp);
                return -1;
            }
            if (path_is_symlink(dst_child) && same_realpath(dst_child, src_child)) {
                count++;
                continue;
            }
            if (path_exists_lstat(dst_child))
                unlink(dst_child);
            if (symlink(src_real, dst_child) != 0) {
                closedir(dp);
                return -1;
            }
        } else {
            struct stat dst_st;
            if (stat(dst_child, &dst_st) != 0 || dst_st.st_size != st.st_size) {
                if (copy_file(src_child, dst_child) != 0) {
                    closedir(dp);
                    return -1;
                }
            }
        }
        count++;
    }
    closedir(dp);
    return count;
}

static int populate_tree(const char *src_dir, const char *dst_dir, const char *ext, int is_symlink_mode)
{
    if (is_symlink_mode && path_is_symlink(dst_dir)) {
        if (same_realpath(dst_dir, src_dir))
            return count_ext_recursive(src_dir, ext);
        unlink(dst_dir);
    }
    if (is_symlink_mode && !path_exists_lstat(dst_dir)) {
        char src_real[PATH_MAX];
        if (!realpath(src_dir, src_real))
            return -1;
        if (mkdir_parent(dst_dir) != 0)
            return -1;
        if (symlink(src_real, dst_dir) != 0)
            return -1;
        return count_ext_recursive(src_dir, ext);
    }
    if (mkdir_p(dst_dir) != 0)
        return -1;
    return populate_tree_walk(src_dir, dst_dir, "", ext, is_symlink_mode);
}

static int cmd_setup(int argc, char **argv)
{
    const char *opt_terraria = NULL;
    const char *opt_extracted = NULL;
    const char *opt_assets_dir = "assets";
    const char *opt_atlas_out = "out/sprites.atlas";
    const char *opt_town_json = NULL;
    const char *opt_town_out = "out/Town.json";
    const char *opt_mode = "symlink";
    int skip_atlas = 0;

    char root[PATH_MAX];
    char assets_dir[PATH_MAX], sprites_dir[PATH_MAX], sfx_dir[PATH_MAX];
    char atlas_out[PATH_MAX], town_out[PATH_MAX];
    char extracted[PATH_MAX], images_src[PATH_MAX], sounds_src[PATH_MAX];
    char town_src[PATH_MAX];
    const char *town_status = "missing";
    int is_symlink_mode;
    int n_sprites, n_sfx = 0;
    uint64_t atlas_bytes = 0;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--terraria") == 0 && i + 1 < argc) {
            opt_terraria = argv[++i];
        } else if (strcmp(argv[i], "--extracted") == 0 && i + 1 < argc) {
            opt_extracted = argv[++i];
        } else if (strcmp(argv[i], "--assets-dir") == 0 && i + 1 < argc) {
            opt_assets_dir = argv[++i];
        } else if (strcmp(argv[i], "--atlas-out") == 0 && i + 1 < argc) {
            opt_atlas_out = argv[++i];
        } else if (strcmp(argv[i], "--town-json") == 0 && i + 1 < argc) {
            opt_town_json = argv[++i];
        } else if (strcmp(argv[i], "--town-out") == 0 && i + 1 < argc) {
            opt_town_out = argv[++i];
        } else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            opt_mode = argv[++i];
        } else if (strcmp(argv[i], "--skip-atlas") == 0) {
            skip_atlas = 1;
        } else {
            fprintf(stderr, "setup: unknown or incomplete option: %s\n", argv[i]);
            return 2;
        }
    }

    if (strcmp(opt_mode, "symlink") == 0) {
        is_symlink_mode = 1;
    } else if (strcmp(opt_mode, "copy") == 0) {
        is_symlink_mode = 0;
    } else {
        fprintf(stderr, "setup: --mode must be 'symlink' or 'copy'\n");
        return 2;
    }

    if (!getcwd(root, sizeof(root)))
        snprintf(root, sizeof(root), ".");

    if (expand_user(opt_assets_dir, assets_dir, sizeof(assets_dir)) != 0 ||
        expand_user(opt_atlas_out, atlas_out, sizeof(atlas_out)) != 0 ||
        expand_user(opt_town_out, town_out, sizeof(town_out)) != 0 ||
        join_path(sprites_dir, sizeof(sprites_dir), assets_dir, "sprites") != 0 ||
        join_path(sfx_dir, sizeof(sfx_dir), assets_dir, "sfx") != 0) {
        fprintf(stderr, "setup: path too long\n");
        return 1;
    }

    if (find_extracted_source(opt_extracted, root, extracted, sizeof(extracted)) != 0) {
        char content[PATH_MAX];
        if (find_terraria_content(opt_terraria, content, sizeof(content)) != 0) {
            fprintf(stderr,
                    "error: no extracted PNG/WAV tree or Terraria Content/ directory found.\n"
                    "Pass --extracted DIR (with Images/ and Sounds/) or --terraria /path/to/Terraria/Content.\n");
            return 1;
        }
        if (snprintf(extracted, sizeof(extracted), "%s/out/cs/assets", root) >= (int)sizeof(extracted))
            return 1;
        if (unpack_xnb_with_dotnet(content, extracted, root) != 0)
            return 1;
    }

    if (join_path(images_src, sizeof(images_src), extracted, "Images") != 0 ||
        join_path(sounds_src, sizeof(sounds_src), extracted, "Sounds") != 0)
        return 1;

    if (!path_is_dir(images_src)) {
        fprintf(stderr, "error: missing Images/ directory under %s\n", extracted);
        return 1;
    }

    n_sprites = populate_tree(images_src, sprites_dir, ".png", is_symlink_mode);
    if (n_sprites < 0) {
        fprintf(stderr, "error: failed to populate sprites in %s\n", sprites_dir);
        return 1;
    }
    if (path_is_dir(sounds_src)) {
        n_sfx = populate_tree(sounds_src, sfx_dir, ".wav", is_symlink_mode);
        if (n_sfx < 0) {
            fprintf(stderr, "error: failed to populate sfx in %s\n", sfx_dir);
            return 1;
        }
    }

    if (find_town_json(opt_town_json, root, town_src, sizeof(town_src)) == 0) {
        if (!same_realpath(town_src, town_out)) {
            if (copy_file(town_src, town_out) != 0) {
                fprintf(stderr, "error: failed to copy %s -> %s\n", town_src, town_out);
                return 1;
            }
        }
        town_status = town_out;
    }

    if (!skip_atlas) {
        if (cmd_pack_impl(sprites_dir, atlas_out, &atlas_bytes) != 0)
            return 1;
    }

    printf("setup_assets ok: source=%s mode=%s sprites=%d sfx=%d town_json=%s atlas=%s bytes=%llu\n",
           extracted, opt_mode, n_sprites, n_sfx, town_status, atlas_out,
           (unsigned long long)atlas_bytes);
    return 0;
}

/* =========================================================================
 * CLI entry point
 * ========================================================================= */

static void usage(FILE *fp)
{
    fprintf(fp,
            "Usage:\n"
            "  pack_atlas pack [ASSETS_DIR] [OUT]\n"
            "      Default ASSETS_DIR: out/cs/assets/Images\n"
            "      Default OUT:        out/sprites.atlas\n"
            "  pack_atlas setup [--terraria DIR] [--extracted DIR] [--assets-dir DIR]\n"
            "                   [--atlas-out PATH] [--town-json PATH] [--town-out PATH]\n"
            "                   [--mode symlink|copy] [--skip-atlas]\n");
}

int main(int argc, char **argv)
{
    if (argc < 2 || strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        usage(argc < 2 ? stderr : stdout);
        return argc < 2 ? 2 : 0;
    }

    if (strcmp(argv[1], "pack") == 0) {
        const char *src_arg = (argc >= 3) ? argv[2] : "out/cs/assets/Images";
        const char *out_arg = (argc >= 4) ? argv[3] : "out/sprites.atlas";
        char src_exp[PATH_MAX], out_exp[PATH_MAX];
        if (expand_user(src_arg, src_exp, sizeof(src_exp)) != 0 ||
            expand_user(out_arg, out_exp, sizeof(out_exp)) != 0) {
            fprintf(stderr, "pack: path too long\n");
            return 1;
        }
        return cmd_pack_impl(src_exp, out_exp, NULL) == 0 ? 0 : 1;
    }

    if (strcmp(argv[1], "setup") == 0)
        return cmd_setup(argc - 2, argv + 2);

    fprintf(stderr, "unknown subcommand: %s\n", argv[1]);
    usage(stderr);
    return 2;
}
