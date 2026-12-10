#include "render.h"

static uint32_t pr_crc32_update(uint32_t crc, const uint8_t *buf, size_t len)
{
    size_t i;
    int bit;
    crc = ~crc;
    for (i = 0; i < len; i++) {
        crc ^= (uint32_t)buf[i];
        for (bit = 0; bit < 8; bit++) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static void pr_put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static int pr_write_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len)
{
    uint8_t hdr[8];
    uint8_t crc_be[4];
    uint32_t crc;
    pr_put_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    crc = pr_crc32_update(0, hdr + 4, 4);
    if (len > 0)
        crc = pr_crc32_update(crc, data, len);
    pr_put_be32(crc_be, crc);
    if (fwrite(hdr, 1, 8, f) != 8) return -1;
    if (len > 0 && fwrite(data, 1, len, f) != len) return -1;
    if (fwrite(crc_be, 1, 4, f) != 4) return -1;
    return 0;
}

int pr_write_png(const la_fb_t *fb, const char *path)
{
    static const uint8_t k_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    uint8_t ihdr[13];
    size_t row_bytes = 1u + (size_t)fb->w * 4u;
    size_t raw_len = row_bytes * (size_t)fb->h;
    size_t max_blk = 65535u;
    size_t n_blks = (raw_len + max_blk - 1u) / max_blk;
    size_t zlen = 2u + raw_len + n_blks * 5u + 4u;
    uint8_t *raw = NULL;
    uint8_t *zbuf = NULL;
    uint32_t s1 = 1u, s2 = 0u;
    size_t y, off = 0, zoff = 0, i;
    FILE *f = NULL;
    int rc = -1;

    raw = (uint8_t *)malloc(raw_len);
    zbuf = (uint8_t *)malloc(zlen);
    if (!raw || !zbuf)
        goto out;

    for (y = 0; y < (size_t)fb->h; y++) {
        raw[y * row_bytes] = 0; /* filter type 0: None */
        memcpy(raw + y * row_bytes + 1u, fb->px + y * (size_t)fb->w * 4u, (size_t)fb->w * 4u);
    }
    for (i = 0; i < raw_len; i++) {
        s1 = (s1 + (uint32_t)raw[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }

    zbuf[zoff++] = 0x78u; /* zlib CMF: deflate, 32K window */
    zbuf[zoff++] = 0x01u; /* zlib FLG: no dict, check bits */
    while (off < raw_len) {
        size_t rem = raw_len - off;
        uint16_t blen = (uint16_t)(rem > max_blk ? max_blk : rem);
        uint16_t nlen = (uint16_t)(~blen);
        uint8_t bfinal = (off + blen >= raw_len) ? 1u : 0u;
        zbuf[zoff++] = bfinal;
        zbuf[zoff++] = (uint8_t)(blen & 0xFFu);
        zbuf[zoff++] = (uint8_t)((blen >> 8) & 0xFFu);
        zbuf[zoff++] = (uint8_t)(nlen & 0xFFu);
        zbuf[zoff++] = (uint8_t)((nlen >> 8) & 0xFFu);
        memcpy(zbuf + zoff, raw + off, blen);
        zoff += blen;
        off += blen;
    }
    pr_put_be32(zbuf + zoff, (s2 << 16) | s1);
    zoff += 4u;

    f = fopen(path, "wb");
    if (!f)
        goto out;
    if (fwrite(k_sig, 1, 8, f) != 8)
        goto out;
    pr_put_be32(ihdr, (uint32_t)fb->w);
    pr_put_be32(ihdr + 4, (uint32_t)fb->h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 6;  /* RGBA */
    ihdr[10] = 0; /* deflate */
    ihdr[11] = 0; /* filter */
    ihdr[12] = 0; /* interlace none */
    if (pr_write_chunk(f, "IHDR", ihdr, 13) != 0)
        goto out;
    if (pr_write_chunk(f, "IDAT", zbuf, (uint32_t)zoff) != 0)
        goto out;
    if (pr_write_chunk(f, "IEND", NULL, 0) != 0)
        goto out;
    rc = 0;

out:
    if (f) fclose(f);
    free(zbuf);
    free(raw);
    return rc;
}


