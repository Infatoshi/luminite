// Canonical Luminite format-3 tick checkpoint loader and rewriter.
//
// Tile chunks reuse the format-2 15-byte record and 64x64 store. Every
// packed field is decoded into typed values. Entity arrays land in
// slot-major pools (env_capacity = 1). Unknown kinds and layouts fail closed.
// All load memory comes from one caller-owned tr_ck_arena_t. Tile arrays
// use tr_world_alloc.

#ifndef TERRARIA_TICK_CHECKPOINT_H
#define TERRARIA_TICK_CHECKPOINT_H

#include <stddef.h>
#include <stdint.h>

#include "terraria/checkpoint.h"
#include "terraria/sim.h"
#include "terraria/unified_random.h"
#include "terraria/world.h"

enum {
    TR_TICK_FORMAT_VERSION = 3,
    TR_TICK_BIN_SECTION_COUNT = 6,
    TR_TICK_ENV_CAPACITY = 1,
    TR_TICK_POOL_NPC = 0,
    TR_TICK_POOL_PLAYER = 1,
    TR_TICK_POOL_PROJECTILE = 2,
    TR_TICK_SEC_IDENTITY = 0,
    TR_TICK_SEC_TILES = 1,
    TR_TICK_SEC_WORLD_GLOBALS = 2,
    TR_TICK_SEC_GENERATION_GLOBALS = 3,
    TR_TICK_SEC_STRUCTURES = 4,
    TR_TICK_SEC_COLLECTIONS = 5,
    TR_TICK_SEC_WORK = 6,
    TR_TICK_SEC_RANDOM = 7
};

#define TR_TICK_MASK_BIT(sec) (UINT32_C(1) << (sec))
#define TR_TICK_MASK_ALL ((UINT32_C(1) << TR_CK_SECTION_COUNT) - UINT32_C(1))
#define TR_TICK_MASK_NO_TILES (TR_TICK_MASK_ALL & ~TR_TICK_MASK_BIT(TR_TICK_SEC_TILES))

enum {
    TR_TICK_OK = 0
};

typedef struct {
    int32_t count;
    tr_ck_value_t *objects;
    uint8_t *active;
    int32_t *type;
    int32_t *net_id;
    int32_t *ai_style;
    float *position_x;
    float *position_y;
    float *velocity_x;
    float *velocity_y;
    float *old_position_x;
    float *old_position_y;
    float *old_velocity_x;
    float *old_velocity_y;
    int32_t *width;
    int32_t *height;
    int32_t *life;
    int32_t *life_max;
    int32_t *damage;
    int32_t *defense;
    int32_t *target;
    int32_t *time_left;
    int32_t *direction;
    int32_t *direction_y;
    int32_t *sprite_direction;
    float *gravity;
    float *max_fall_speed;
    float *scale;
    float *rotation;
    float *ai[TR_NPC_AI_VALUES];
    float *local_ai[TR_NPC_AI_VALUES];
    int32_t *buff_type[TR_MAX_NPC_BUFFS];
    int32_t *buff_time[TR_MAX_NPC_BUFFS];
    uint64_t *flags;
} tr_tick_npc_pool_t;

typedef struct {
    int32_t count;
    tr_ck_value_t *objects;
    uint8_t *active;
    int32_t *type;
    int32_t *who_am_i;
    int32_t *width;
    int32_t *height;
    int32_t *direction;
    int32_t *stat_life;
    int32_t *stat_life_max;
    int32_t *stat_mana;
    int32_t *selected_item;
    float *position_x;
    float *position_y;
    float *velocity_x;
    float *velocity_y;
    /* Lazy slot decode: slots kept as raw byte ranges at load and decoded
     * into objects[] on first bind/splice (tr_tick_player_pool_decode).
     * Main.player is most of the collections payload and only active slots
     * are ever bound or spliced. All arena-owned; zeroed when not lazy. */
    uint8_t *lazy_pending;      /* per slot: 1 = still raw */
    size_t *lazy_end;           /* slot end offsets into the payload */
    const uint8_t *lazy_p;      /* payload start */
    size_t lazy_n;              /* payload size */
    size_t lazy_start0;         /* first slot starts after the array header */
    int lazy_depth;
    int lazy_elem_kind;
    char *lazy_elem;            /* element CLR for decode_value */
    tr_ck_arena_t *lazy_arena;
    int32_t lazy_proto;         /* decode-memo prototype slot, -1 = none */
    /* Arena span [lazy_proto_lo, lazy_proto_hi) of the prototype's decoded
     * tree, offsets into lazy_arena; valid (lazy_proto_ok) only while no
     * other allocation interleaved (player_clone_fast). */
    size_t lazy_proto_lo;
    size_t lazy_proto_hi;
    int lazy_proto_ok;
    int32_t *lazy_who_off;      /* per slot: "whoAmI" payload offset, -1 = none */
    /* Per slot: 1 = objects[slot] aliases the prototype's tree (decode
     * memo, raw diff was exactly the whoAmI i32). The alias is read-only:
     * a store-back or tree edit must materialize first (see
     * tr_tick_player_pool_materialize). All arena-owned. */
    uint8_t *shared;
} tr_tick_player_pool_t;

typedef struct {
    int32_t count;
    tr_ck_value_t *objects;
    uint8_t *active;
    int32_t *type;
    int32_t *ai_style;
    int32_t *who_am_i;
    int32_t *owner;
    int32_t *identity;
    int32_t *width;
    int32_t *height;
    float *position_x;
    float *position_y;
    float *velocity_x;
    float *velocity_y;
    uint64_t *flags;
} tr_tick_projectile_pool_t;

typedef struct {
    int32_t count;
    tr_ck_value_t *objects;
    uint8_t *active;
    int32_t *type;
    int32_t *net_id;
    int32_t *stack;
    int32_t *prefix;
    int32_t *who_am_i;
    int32_t *width;
    int32_t *height;
    float *position_x;
    float *position_y;
    float *velocity_x;
    float *velocity_y;
    uint64_t *flags;
} tr_tick_item_pool_t;

typedef struct tr_tick_checkpoint {
    int32_t schema_version;
    int32_t format_version;
    int32_t width;
    int32_t height;
    int32_t chunk_size;
    int32_t chunk_count_x;
    int32_t chunk_count_y;
    int32_t chunk_count;
    char operation[64];
    char chunk_store[4096];
    char schema_sha256[65];
    char root_hex[65];
    char section_hex[TR_CK_SECTION_COUNT][65];
    uint8_t root[TR_CK_DIGEST_LEN];
    uint8_t section_digest[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN];
    tr_ck_chunk_t *chunks;
    tr_ck_identity_t identity;
    tr_ck_section_t bin_section[TR_TICK_BIN_SECTION_COUNT];
    tr_world_t world;
    int world_owned;
    int32_t field_count;
    size_t value_count;
    tr_unified_random_t main_rand;
    tr_unified_random_t gen_rand;
    int32_t gen_rand_seed;
    int32_t last_seed;
    int has_rng;
    tr_tick_npc_pool_t npcs;
    tr_tick_player_pool_t players;
    tr_tick_projectile_pool_t projectiles;
    tr_tick_item_pool_t items;
    uint32_t loaded_mask;
    char source_dir[4096];
    uint8_t *chunk_digest_cat;
    uint8_t *chunk_dirty;
    int32_t chunk_dirty_any;
    /* Per-chunk write generation: tr_tick_mark_tile_dirty stamps
     * ++chunk_gen_clock. Never cleared, so a reader can tell whether a
     * region changed since it last looked. chunk_gen_epoch is unique per
     * load. */
    uint64_t *chunk_gen;
    uint64_t chunk_gen_clock;
    uint64_t chunk_gen_epoch;
    /* Retained packed collections.bin. Tape digest ticks splice dirty
     * entity slots into this buffer and SHA-256 it directly. */
    uint8_t *pack_retain;
    size_t pack_retain_n;
    size_t pack_retain_cap;
    int pack_retain_ready;
    int col_idx_ready;
    int32_t col_nfields;
    /* Collections fields (bit = field index < 64) that tick code rewrote in
     * the value tree (e.g. Main.sign from a tombstone). Once set, the
     * field is repacked like Main.dust every store. */
    uint64_t col_sticky_repack;
    size_t col_plen_off[16];
    size_t col_payload_off[16];
    size_t col_payload_len[16];
    int32_t col_nslots[16];
    int8_t col_pool[16];
    size_t *col_slot_off[16];
    size_t *col_slot_len[16];
    uint8_t *pack_scratch;
    size_t pack_scratch_n;
    /* Why prepare_digest last dropped the retained pack (empty: never). */
    char col_fallback_err[160];
    uint8_t player_slot_dirty[256];
    /* Player slots whose tree was edited in place (PinTickIdentity's
     * releaseUseItem / _projectilesToInteractWith writes) since the last
     * splice. Inactive slots are otherwise never marked dirty: their sim
     * fingerprint moves (the 70 KB struct padds and holds unbound fields)
     * but their trees still encode back to the recorded bytes. */
    uint8_t player_tree_edited[256];
    uint8_t npc_slot_dirty[201];
    uint8_t proj_slot_dirty[1001];
    uint8_t item_slot_dirty[401];
    int col_splice_any;
    int col_splice_shifted;
    size_t col_splice_min_off;
    uint8_t col_digest[TR_CK_DIGEST_LEN];
    int col_digest_valid;
    void *col_sha_mids;
    int32_t col_sha_nmid;
    size_t col_sha_ready_n;
    /* Set by collections splices while a state log is open: slot s of
     * collections field f changed bytes since the last capture. */
    uint8_t *log_slot_touched[16];
    /* tr_tick_ck_bin_field's memo: a name's address -> its field index
     * (-1: no such field). Lookup speed only, not state. */
    struct {
        const char *name;
        int32_t sec;
        int32_t idx;
    } bin_memo[32];
    int32_t bin_memo_n;
    /* Opt-in RL fast-path: skip tr_tick_mark_tile_dirty when nonzero (default 0). */
    int skip_dirty;
} tr_tick_checkpoint_t;

const char *tr_tick_schema_sha256_hex(void);
int32_t tr_tick_schema_field_count(void);
int32_t tr_tick_schema_include_count(void);
int32_t tr_tick_schema_layout_count(void);
int tr_tick_packed_lookup(int section, const char *name, uint8_t *kind, const char **clr);
int32_t tr_tick_packed_count(int section);
const char *tr_tick_packed_name(int section, int32_t i);
uint8_t tr_tick_packed_kind(int section, int32_t i);
const char *tr_tick_packed_clr(int section, int32_t i);
int tr_tick_layout_index(const char *wire);
int tr_tick_layout_index_n(const char *wire, size_t n);
const char *tr_tick_layout_wire(int idx);
const char *tr_tick_layout_base(int idx);
int32_t tr_tick_layout_n(int idx);
const char *tr_tick_layout_field_name(int idx, int32_t field);
uint8_t tr_tick_layout_field_kind(int idx, int32_t field);
const char *tr_tick_layout_field_clr(int idx, int32_t field);

void tr_tick_checkpoint_init(tr_tick_checkpoint_t *ck);

/* Field `name` of ck->bin_section[sec], or NULL. The tick asks for the same
 * few static fields every tick and a scan costs a strcmp per field, so the
 * answer is kept per checkpoint, keyed by the name's address (pass a string
 * literal). */
tr_ck_field_t *tr_tick_ck_bin_field(tr_tick_checkpoint_t *ck, int32_t sec, const char *name);
void tr_tick_checkpoint_release(tr_tick_checkpoint_t *ck);

/* Decode one lazily-kept Main.player slot (see tr_tick_player_pool_t) into
 * objects[slot] on first use. No-op when the pool was not loaded lazily or
 * the slot is already decoded. Returns TR_CK_OK or the error code. */
int tr_tick_player_pool_decode(tr_tick_checkpoint_t *ck, int32_t slot);

/* Give a shared-tree slot (see tr_tick_player_pool_t.shared) its own tree:
 * fast-clone of the prototype's tree plus the whoAmI fixup from the slot's
 * own raw bytes. No-op when the slot is not shared or has no tree yet.
 * Returns TR_CK_OK or the error code. */
int tr_tick_player_pool_materialize(tr_tick_checkpoint_t *ck, int32_t slot);

/* The whoAmI i32 of a lazily-kept slot, read from its own raw bytes (LE).
 * who_am_i is the slot index, but the raw value is the truth the decode
 * memo's tree path would have patched in. -1 when unavailable. */
int32_t tr_tick_player_pool_who_raw(const tr_tick_checkpoint_t *ck, int32_t slot);

/* Patch a top-level BOOL field of a still-pending slot in its raw bytes
 * (same length). Returns 1 when patched, 0 when the slot already has a
 * tree, negative on a malformed range. */
int tr_tick_player_pool_patch_bool(tr_tick_checkpoint_t *ck, int32_t slot,
                                   const char *name, uint8_t val,
                                   const char *probe, int *probe_is_null);

/* A process-wide cache of the last decoded tile section: with it on, a load
 * whose tiles section digest equals the cached one copies the decoded
 * arrays instead of reading, hashing and decoding every chunk (tick_accept
 * --batch: most confs share one tiles digest). Off by default. */
void tr_tick_checkpoint_set_tile_cache(int on);

/* A process-wide cache of verified tile chunks by content digest. With
 * recording on, every chunk a load reads and verifies (size, SHA-256, decode
 * then encode round trip) is kept; with use on, a load takes a cached
 * chunk's bytes instead of reading, hashing and re-verifying the file.
 * tick_tape --batch warms it in the fork-server parent from the first run's
 * input, so each child inherits it (most inputs share 99.8% of their
 * chunks). Off by default. */
void tr_tick_checkpoint_chunk_cache(int use, int recording);

int tr_tick_checkpoint_load(const char *path,
                            tr_ck_arena_t *arena,
                            tr_tick_checkpoint_t *out,
                            char *err,
                            size_t err_cap);

/* Load only sections whose bit is set in section_mask. Identity is always
 * parsed. Tiles and any section whose packed manifest digest equals
 * skip_digest[sec] (when skip_digest is non-NULL) are not read or decoded.
 * skip_digest is TR_CK_SECTION_COUNT * TR_CK_DIGEST_LEN bytes, or NULL. */
int tr_tick_checkpoint_load_sections(const char *path,
                                     tr_ck_arena_t *arena,
                                     tr_tick_checkpoint_t *out,
                                     uint32_t section_mask,
                                     const uint8_t *skip_digest,
                                     char *err,
                                     size_t err_cap);

int tr_tick_checkpoint_rewrite(const tr_tick_checkpoint_t *ck,
                               const char *dest,
                               tr_ck_arena_t *arena,
                               char *err,
                               size_t err_cap);

/* Re-pack loaded bin sections, refresh section and root digests, and write a
 * checkpoint that may differ from the bytes that were loaded. Unloaded
 * sections are hard-linked or copied from source_dir. */
int tr_tick_checkpoint_write_mutated(tr_tick_checkpoint_t *ck,
                                     const char *dest,
                                     tr_ck_arena_t *arena,
                                     char *err,
                                     size_t err_cap);

/* Pack one loaded bin section into arena scratch and SHA-256 it. Restores
 * arena->used. Canonical encode, so the digest matches the fixture section
 * digest iff every packed field matches. */
int tr_tick_section_sha256(const tr_ck_section_t *sec,
                           tr_ck_arena_t *arena,
                           uint8_t digest[TR_CK_DIGEST_LEN],
                           char *err,
                           size_t err_cap);

/* Re-hash tiles from the live arrays and re-pack loaded bin sections, then
 * refresh section and root digests. Scratch comes from arena remaining
 * space and is released. Does not write files. */
int tr_tick_checkpoint_recompute_root(tr_tick_checkpoint_t *ck,
                                      tr_ck_arena_t *arena,
                                      char *err,
                                      size_t err_cap);

/* After prepare_digest: compare the incremental collections pack and tile
 * chunk digests with a full re-encode of the live state; TR_CK_OK or
 * TR_CK_ERR_HASH naming the first stale field, slot or chunk (tick_tape
 * digest_check). The tile cache is left corrected. */
int tr_tick_checkpoint_digest_check(tr_tick_checkpoint_t *ck, char *err, size_t err_cap);

/* Drain COW collection-hash children before pack_retain is memmoved. */
void tr_tick_set_col_shift_hook(void (*fn)(void));

/* Tiles + collections splice + non-collections section hashes. Does not
 * SHA-256 pack_retain. */
int tr_tick_checkpoint_prepare_digest(tr_tick_checkpoint_t *ck,
                                      tr_ck_arena_t *arena,
                                      char *err,
                                      size_t err_cap);

/* prepare_digest minus the non-collections section hashes: dirty tile
 * chunk digests and the collections splice, all the state log reads.
 * Leaves section_digest stale; digest checks call prepare_digest. */
int tr_tick_checkpoint_prepare_statelog(tr_tick_checkpoint_t *ck,
                                        tr_ck_arena_t *arena,
                                        char *err,
                                        size_t err_cap);

int tr_tick_checkpoint_hash_collections(tr_tick_checkpoint_t *ck,
                                        uint8_t digest[TR_CK_DIGEST_LEN]);

int tr_tick_checkpoint_finish_root(tr_tick_checkpoint_t *ck,
                                   const uint8_t col_digest[TR_CK_DIGEST_LEN]);

int tr_tick_checkpoint_collections_changed(const tr_tick_checkpoint_t *ck);

/* Mark the 64x64 tile chunk that contains (x, y) dirty so the next
 * recompute_root re-hashes only changed chunks. */
void tr_tick_mark_tile_dirty(tr_tick_checkpoint_t *ck, int32_t x, int32_t y);
/* Mark a non-pool collections field (by name) as rewritten in the value
 * tree, so stores and the state log repack it from then on. */
void tr_tick_collections_touch(tr_tick_checkpoint_t *ck, const char *name);

/* Re-hash dirty 64x64 chunks into the cached concat. No-op when none are
 * dirty. Call once per tick so digest_every does not walk a 12-tick dirty
 * set that covers most of the world. */
int tr_tick_checkpoint_refresh_dirty_tiles(tr_tick_checkpoint_t *ck);

size_t tr_tick_entity_index(int32_t slot, int32_t count);

/* Per-tick state log, format LSL1 (reader: scripts/statelog.py; oracle
 * writer: LuminiteStateLog.cs in strip patch 0078). state.zst holds every
 * entry and tile chunk at the first capture, then only what changed, as
 * byte ranges. This writer is exact: every changed key every tick
 * (cold_period 1). Entries are the checkpoint encoding split per schema
 * field and per pool slot, keyed "<wg|gg|st|co|wk|rn>:<path>[slot]".
 * Collections entity slots are the bytes the collections digest hashes. */
typedef struct tr_tick_statelog tr_tick_statelog_t;

tr_tick_statelog_t *tr_tick_statelog_open(const char *dir, const tr_tick_checkpoint_t *ck,
                                          char *err, size_t err_cap);
/* Encode on n threads (default 1) from the second capture on; the
 * stream is the same for any n. Call before the first capture. */
int tr_tick_statelog_detach(tr_tick_statelog_t *log);
int tr_tick_statelog_attach(tr_tick_statelog_t *log, const char *dir, const tr_tick_checkpoint_t *ck,
                            char *err, size_t err_cap);
void tr_tick_statelog_set_threads(tr_tick_statelog_t *log, int nthreads);
/* fn(arg, i) for i in [0, n) on the log's threads (log is ud); in order
 * on the caller before the threads start. Fits tr_tick_sim_t.par_for. */
void tr_tick_statelog_par_for(void *ud, int32_t n, void (*fn)(void *arg, int32_t i), void *arg);
/* tr_tick_checkpoint_prepare_statelog with the encoding and tile
 * hashing on the log's threads; same checkpoint bytes and digests. */
int tr_tick_statelog_prepare(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck,
                             tr_ck_arena_t *arena, char *err, size_t err_cap);
/* ck must be current: tr_tick_sim_store, then tr_tick_statelog_prepare
 * (or prepare_statelog, or prepare_digest). */
int tr_tick_statelog_capture(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck,
                             int32_t tick, int64_t rand_draws, uint64_t rand_state,
                             char *err, size_t err_cap);
/* Event line; attaches to the next capture's tick. */
void tr_tick_statelog_text(tr_tick_statelog_t *log, int32_t tick, const char *channel,
                           const char *text);
/* Flushes, waits for zstd, writes statelog.json. Nonzero on failure. */
int tr_tick_statelog_close(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck,
                           const char *summary_json);

#endif
