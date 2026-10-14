/* fp_liq.h: the shared liquid reference ("LREF" blob section), written by
 * full_cpu's recorder (fc_lref) and applied by full_gpu (tg_liq_follow).
 *
 * Liquid.UpdateLiquid reads only the tiles, the liquid list and buffer, the
 * liquid work fields and WorldGen.genRand. Worlds forked from one save keep
 * all of those equal until a world changes a tile, touches the list or
 * draws genRand itself, so one idle reference world's step serves them all.
 * Per step the record holds, in order: fp_lref_hdr_t, nw fp_lref_wr_t tile
 * writes, nd sim byte runs (fp_lref_run_t, then the bytes padded to 8),
 * then the nl liquid entries and nb buffer entries after the step. */
#ifndef FP_LIQ_H
#define FP_LIQ_H

#include <stdint.h>

enum { FP_LREF_NW = 19 }; /* liquid work fields 0 .. TR_WU_FLD_MAIN_LIQUID_BUFFER */

typedef struct {
    uint32_t bytes;    /* whole record */
    uint32_t flags;    /* bit 0: shareable (the step drew no Main.rand, rc OK) */
    uint32_t nw, nd, nl, nb;
    int32_t wi_pre[FP_LREF_NW], wi_post[FP_LREF_NW];
    uint8_t wb_pre[FP_LREF_NW], wb_post[FP_LREF_NW];
    uint8_t pad[2];
    tr_rng_stream_t gen_pre, gen_post;
} fp_lref_hdr_t;

typedef struct {
    uint32_t id;    /* tile index */
    uint32_t layer; /* 0 type, 1 wall, 2 liquid, 3 visibility, 4 state */
    uint64_t val;
} fp_lref_wr_t;

typedef struct {
    uint32_t off, len;
} fp_lref_run_t;

/* The device's view: records and per-env follow state (full_gpu.cu). */
typedef struct {
    const uint8_t *buf;   /* the records */
    const uint64_t *off;  /* offset of record s */
    int32_t nt;           /* records */
    uint8_t *sync;        /* per env: 1 while it follows the reference */
    int32_t *step;        /* per env: liquid steps taken */
} fp_lq_t;

#endif
