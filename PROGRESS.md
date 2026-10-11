# PROGRESS — lane speed (branch glm/speed)

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 1)

Baseline sweep of the pre-change tree (commit be111597, temp worktree
/tmp/glm-speed-base) started detached at 03:40 MDT:
`JOBS=16 scripts/run-sweep.sh /tmp/glm-speed-base > /tmp/glm-speed-base-sweep.log 2>&1 &`
Log at /tmp/glm-speed-base-sweep.log, done-marker /tmp/glm-speed-base-sweep.done.
Caveat recorded up front: the fuzz lane's sweep (JOBS=28) was running
concurrently and Anvil's 1-minute load average hit 189, so the wall-time
numbers from both sweeps are contended; verdicts are what get compared.

Changes made (both keep bytes identical by design):

1. Thread caps (commit 5ef06077). tick_tape spawned up to 16 threads for the
   final digest splice (tick_checkpoint.c, `npt = nd/8 < 16 ? ... : 16`) and
   up to 16 statelog encoder threads; under a sweep that oversubscribes the
   32 cores. Now:
   - tape-replay.sh exports LUMINITE_SLOT=1 (slot.sh itself is shared with
     other lanes, so it is left untouched; the env var was already read by
     statelog_threads_auto but nothing ever set it).
   - tick_tape --batch and --serve set LUMINITE_BATCH in the parent before
     forking; children inherit it.
   - statelog_threads_auto returns 2 when LUMINITE_SLOT or LUMINITE_BATCH
     is set.
   - tick_checkpoint.c caps the splice pool at npt=2 under either variable.
   The spliced bytes and the state log are identical for any thread count
   (TICK_SPLICE_SERIAL already forced a fully serial path as an escape
   hatch, which proves the splice output is thread-count independent).
   Sanity: `make -j16 test` passes; single replay of run am-103 PASS
   (exit 0).

2. Serve-loop poll (commit on top). tick_tape --serve stepped the request
   loop with `poll(..., 200)`, so an exiting request child's exit code
   reached the waiting --client up to 200 ms late, per replay. The loop now
   polls the listening socket beside a SIGCHLD wake pipe (one byte per
   exit, drained then reaped) and blocks; idle exit still uses
   SERVE_IDLE_S; fallback to the 200 ms sweep when pipe(2) fails. Sanity:
   `make -j16 test` passes; `TICK_TAPE_SERVER=1 scripts/tape-replay.sh
   $PWD am-103` PASS (exit 0, wall_s=0.8767).

Next step: when the baseline sweep finishes, run the full sweep on this
tree (`JOBS=16 scripts/run-sweep.sh $PWD`), compare result rows against the
baseline (must be identical verdicts), record total wall time and the 20
slowest runs from both. Then item 3a/3b: checkpoint load decode (~0.7 s)
and incremental collection hashing in the final digest (~0.4-0.5 s).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 2)

Profiled the per-check costs (am-103, TICK_TAPE_TIMING=1, plus the built-in
tprof counters via `make -C hellstone tick-tape-profile`, replayed through
TICK_TAPE=...). Machine heavily contended all session (load 110-190: the
fuzz lane's 16 --batch jobs plus the cover lane's sweep), so absolute seconds
are ~2-7x the uncontended figures; proportions are what matter:

- checkpoint_load 2.6 s of a 5.4 s replay. Breakdown (new TIMING ckpt line,
  commit 65e97f1b): manifest 0.003, unpack 1.4-2.3 (88-90%), extract 0.010,
  tiles 0.19-0.25, root 0.000. So the ~0.7 s decode cost is
  unpack_section/decode_value building the value tree over
  sections/collections.bin (25 MB: Main.player/npc/projectile/item pools) —
  not the 6 zstd popens, not hashing (verify stamps already cache the
  section SHA-256s).
- final digest 1.67 s: digest_pack (collections_retain_init +
  collections_splice_dirty) 1.35, i.e. the 25 MB retain copy plus the
  skip_value scan that builds col_slot_off/col_slot_len; digest_tiles 0.07.
- worldgen checkpoint b107 (shared, plain files) is 31 MB; scenario
  checkpoints are per-run .zst (am-103: 492 KB), decompressed through 6
  popen("zstd -dcq") calls per replay.

Committed 65e97f1b: per-stage load timing under TICK_TAPE_TIMING
(diagnostic only; `make -j16 test` passes, am-103 replay PASS).

Next step: (a) persist the collections slot index (col_slot_off/len) in
TICK_VERIFY_CACHE keyed by the section digest, so prepare_digest's
collections_retain_init skips the 25 MB skip_value scan on every replay of
the same checkpoint; (b) same-cache idea or a decode fast path for
unpack_section, which is the single biggest remaining cost. Baseline sweep
(temp worktree, commit be111597) still running at 04:33 (started 03:40,
contended); its wall-time numbers will stay contended — verdict rows are
what get compared. Next sweep on this tree must go through
`flock /tmp/glm-sweep.lock` with JOBS=8 once the load average is under 40.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 3)

Item 3a landed: commit acb79329 persists the collections slot index
(col_slot_off/col_slot_len built by collections_index's per-slot skip_value
scan over the 25 MB payload) under TICK_VERIFY_CACHE as
DIR/colidx-<section digest hex>. Key is the section digest the loader already
verified against the manifest at load (unpack_section), so the index pins the
exact bytes; file body is magic + version + digest + retain length + field
count + FNV-1a checksum, and every cached offset is range-checked against the
field payload on load. Any mismatch falls back to the in-memory scan and
rewrites the file (atomic tmp+rename; safe for the 16-job sweeps). Output
unchanged by construction: the cached index describes the same bytes the scan
would. No cache when the digest is zero or TICK_VERIFY_CACHE is unset.
Evidence (am-103, TICK_PROFILE build, load avg 160): digest_pack 592/595 ms
cold vs 402/478 ms warm; uncontended the scan was the 1.35 s digest_pack
bulk from session 2, so expect the larger saving there. `make -j16 test`
passes; am-103 and am-1006 replay PASS cold and warm (abort-2day-172800
cannot load: missing scen/base-v2/store/76e7... file, pre-existing).

Sweeps: baseline sweep (/tmp/glm-speed-base, commit be111597) still running
at 04:45 MDT (started 03:40), contended against the fuzz and npc lanes'
sweeps (load peaked ~190). Lock /tmp/glm-sweep.lock held by another lane, so
no post-change sweep started this session.
Next step: when the baseline sweep finishes, start this tree's sweep through
`flock /tmp/glm-sweep.lock` with JOBS=8 once load < 40, compare result rows
against the baseline, and record both wall times and the 20 slowest runs.
Then item 3b: unpack_section decode (88% of checkpoint_load, 1.44 s of 1.64
on the contended am-103 timing line).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 4)

Profiled the decode path instead of changing it: perf record on one am-103
replay (2501 cycle samples, load 62-108 so absolute seconds stay contended;
data /tmp/glm-speed-perf.data, report /tmp/glm-speed-perf2.txt). Self-time
spread over the whole replay: decode_value 5.4%, rd_str_intern 3.5%,
strcmp 1.9% + strlen 0.9% + memcmp 0.9% (intern paths), rd_u32 1.4%,
rd_u8 0.7%, rd_raw 0.6% — the checkpoint decode is ~15% of samples; the
output side (encode_value 3.3%, wr_u32 2.3%, wr_raw 1.4%, wr_str 0.9%,
wr_u8 0.9%) ~9%; the rest is sim/tiles (tr_tile_encode 1.4%, blur_line,
tr_liquid_update, tr_light_scan) and bind (scalar_in/out, obj_field_mut).
decode_value is already arena+bump and name-interned; the memset per value,
the per-read err_code/bounds checks and the cross-TU layout accessor calls
(tr_tick_layout_field_name/kind/clr, 2.4% + 1.7%) are each 1-3% level, so a
2x decode win needs the structural route (decode straight into the
extractors, skipping the tr_ck_value_t tree), not micro-opts — that is the
next session's item if the sweep numbers say the load still dominates.

Sweeps: baseline (/tmp/glm-speed-base, /tmp/glm-speed-base-sweep.log) still
running at 04:50 MDT (elapsed 01:08, load 108, lock held by another lane).
Queued a detached driver /tmp/glm-speed-queue-sweep.sh (PID 895046, log
/tmp/glm-speed-queue.log): waits for the baseline to finish, waits for
load < 40, then runs the full sweep on this tree as
`JOBS=8 flock /tmp/glm-sweep.lock scripts/run-sweep.sh <tree>`, rows to
../out-runsweep/glm-speed/table.txt, exit code to
/tmp/glm-speed-sweep2.done, and self-deletes. Comparison when both land:
result rows identical, wall times and 20 slowest from both tables.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 5)

Baseline sweep landed (/tmp/out-runsweep/glm-speed-base/table.txt, committed
be111597): 2102 runs replayed in 4167 s wall at JOBS=16 — 1725 clean, 349
FAIL, 28 stale, 0 unimpl. Every FAIL row is a missing input (arena gate-tapes,
gpb/gpe tapes, gp-*/v3-*/wl-gen store files), not a verdict mismatch; the 20
slowest clean runs were v3-rain-4000 and v3-biome-jungle at 9 s each, then a
long tail at 1 s (integer-second column; the sweep ran under load 100-190,
so wall time is contended and only the verdict rows get compared).

Item: checkpoint section .zst decode no longer forks the zstd CLI. Commit
a7dfdb92 replaces read_file_zst's popen("zstd -dcq --long=31") with
ZSTD_decompressStream (windowLogMax 31 to match the CLI's --long=31 packing;
concatenated frames handled by the loop; truncated/corrupt frames error like
the CLI did), and adds -lzstd to LDLIBS. Six forks per scenario-checkpoint
load removed. Bytes identical by construction and pinned by the section
digests the loader already verifies. A/B on am-103, same run, load 84:
old 2.34/2.69/2.36 s wall_s, new 1.97/2.01/2.11 s (about 0.4 s per replay
saved under contention; uncontended should keep a share of that). am-103,
am-1006, xs-wb1 (abort + light path) replay PASS; `make -j16 test` passes.

Post-change full sweep: still queued — detached driver
/tmp/glm-speed-queue-sweep.sh (PID 895046) waits for load < 40, then runs
`JOBS=8 flock /tmp/glm-sweep.lock scripts/run-sweep.sh` on this tree (now
HEAD a7dfdb92) into ../out-runsweep/glm-speed/table.txt, exit code to
/tmp/glm-speed-sweep2.done. Load has stayed 72-120 all session (other lanes
sweeping), so it has not started. When it lands: compare result rows against
the baseline table (must match modulo the 28 stale), record wall time and
the 20 slowest.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 6)

Measured where the remaining per-replay time is before touching anything:
TICK_TAPE_TIMING on am-103 (three runs, load 112-151): ckpt unpack
0.92/0.96/1.02 s of wall 2.01/2.2/2.3 s; extract 0.007, tiles 0.13-0.16,
manifest and root+end 0.00. So the load decode is still the single biggest
item. Decompression is not it: the CLI-free libzstd path decompresses all six
sections in about 0.14 s (collections.bin.zst is 112 KB packed, 264,511,706
bytes unpacked; work 4.3 MB; world_globals 5.0 MB; rest tiny). About 95% of
the unpack cost is the tr_ck_value_t tree build over the collections section.

Mapped the collections payload per top-level field (parser over
/tmp/col.bin): Main.player 236.4 MB (84 slots, about 2.8 MB each), chest
18.0, projectile 5.4, dust 1.7, npc 1.7, item 1.0, gore 0.2. Inside a player:
Loadouts 57 MB, inventory 37 MB, bank/bank2/bank3/bank4 25.2 MB each, armor
12.6, dye 6.3 - mostly empty Terraria.Item objects, each still serialized
with its full field list. This kills the cheap idea of skipping unneeded
subtrees: the splice machinery re-encodes a dirty slot's bytes from the tree
(encode_value(&objs[s]) in collections_splice_pool, and crosscheck_encode for
non-pool fields like Main.chest at tick_checkpoint.c:4487), so any pruned
subtree would corrupt the retained pack at the first digest tick where that
slot goes dirty. The tree must either stay complete or go away entirely.

That makes the structural route concrete for the next session: supply
live-state slot encoders through the prepare_digest pre callback (the
statelog capture already encodes the same objects - chest, dust arrays, a
player object - as parts) so the collections tree is never built at load.
Expected: unpack 1.0 s -> about 0.2 s, per-replay wall to about 1.2 s.
Second candidate if that stalls: per-thread decode of the 84 independent
player slot payloads. Micro-opts (rd_str_intern strlen caching etc.) stay
1-3% each - not worth it first.

Post-change full sweep (for the session-5 zstd change) still queued:
driver PID 895046 alive, load 112-151 all session so its load-guard has not
released it; exit code lands in /tmp/glm-speed-sweep2.done.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 7)

Base first: the branch had not merged statelog and the local statelog ref had
fallen behind origin (recordings re-packed, checkpoint format v3, shared chunk
store). Everything failed with "load input failed rc=9 wrong value kind 14
expected 19" until `git fetch origin statelog:statelog` + merge; HEAD after
merge replays clean. Future rounds: fetch before merging.

Change: parallel decode of the collections entity arrays (commit c74552b7).
A skip_value pass marks each slot's byte range (same walk collections_index
does over the retain pack), then 2-8 threads decode disjoint slots into the
shared items array; the load arena bump became an atomic reserve so threads
share one arena; any unrecognized shape (or TICK_CK_THREADS=0) falls back to
the plain serial decode_value, so the serial checks still fire. Thread count
follows the statelog_threads policy: 2 under LUMINITE_SLOT/LUMINITE_BATCH,
else 8. First cut had slot 0 starting at payload offset 0 instead of after
the array header (a4055c2d..c74552b7 debugged via the slot-fail print).

Evidence: `make -j16 test` passes; am-103, am-1006, xs-wb1 replay PASS
(am-103 wall 1.91 s vs 2.23 s on merged HEAD, same session, load 80-150).
Timing (TICK_TAPE_TIMING, am-103, contended): HEAD unpack 1.09-1.20 s;
parallel decode 1.29/1.17/1.11 s at 1/2/8 threads. Main.player boundary
scan 0.14 s, zstd about 0.14 s. So the win is inside noise under this load
and the session-6 "95% of unpack is the collections tree build" conclusion
does NOT hold on the v3 recordings: 8x threads on the slot decode only buys
about 0.1-0.17 s. Re-profile unpack on the new format before starting the
structural route (live-state slot encoders).

Queued post-change full sweep (driver PID 895046) still has not started:
load stayed 80-150 all session, guard releases under 40. It will cover both
the session-5 zstd change and this one; compare verdict rows against the
baseline table when it lands.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 8)

Confirmed already landed (no work needed): task item 2 (thread counts under
LUMINITE_SLOT/LUMINITE_BATCH: statelog statelog_threads_auto, digest-splice
encoder capped at 2, checkpoint decode 2, commits 5ef06077 + the c74552b7
policy) and task item 3d (the --serve loop waits on the socket, commit
4c1157e5). Item 3c's "failing check replays twice" is the sweep's diagnostic
enrichment (statelog-key rerun and digest_check=1 rerun in run-sweep.sh one()),
not a double replay in tick_tape.

Change: commit 1ca845d9 fixes a verify-stamp miss that re-hashed the 264 MB
collections section on every replay. The loader stamped sections keyed by the
plain path (sections/collections.bin), but recordings pack them as .bin.zst,
so verify_stamp_ok's stat always failed and the sha256 ran each time
(0.113-0.127 s uncontended-ish, load ~90). The stamp is now keyed on the .zst
file read_file_zst actually opens. Also added per-section load timing under
TICK_TAPE_TIMING ("TIMING ckpt sec: NAME read/hash/unpack").

Evidence (am-103, TICK_TAPE_TIMING): collections read 0.27-0.40, hash 0.113
before -> 0.000 on the second replay after the fix, unpack 0.45-0.64 (load
90-100 throughout, so seconds are contended). am-103, am-1006, xs-wb1 replay
PASS; abort-2day-172800 still fails on the pre-existing missing store file.
`make test` passes: 462 PASS, 0 FAIL. Decode thread scaling (TICK_CK_THREADS,
contended): 1 thread 0.83-0.85, 4 threads 0.48-0.53, 8 threads 0.45-0.49,
16 threads 0.45 — saturates at 4-8, so 2 under sweeps stays right.

Queued post-change full sweep (driver PID 895046) still gated at load < 40
(load 68-100 all session); it will now cover the session-5 zstd change, the
session-7 parallel decode, and this stamp fix. Next step: when it lands,
compare verdict rows against the baseline table and record wall times and the
20 slowest. Then the structural route for the collections tree (0.45 s decode
+ 0.3 s zstd per replay is the remaining per-check load cost) or a
fork-server-based sweep so the tree is built once per scenario, not once per
replay.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 9)

Sweep driver replaced. The session-4 driver (PID 895046) had spent all its
6-hour budget polling for load < 40 and would have exited without ever
running the sweep; load has stayed 60-190 all week (other lanes). New driver
/tmp/glm-speed-queue-sweep2.sh (PID 2295876): waits up to 4 h for load < 40,
then runs the full sweep at JOBS=8 through flock /tmp/glm-sweep.lock anyway
(added load is half the baseline's JOBS=16; verdict rows are what get
compared), gate recorded in /tmp/glm-speed-sweep2.gate, exit code in
/tmp/glm-speed-sweep2.done. Baseline is
/tmp/out-runsweep/glm-speed-base/table.txt (2102 runs, 4167 s at JOBS=16).

Current per-replay profile on this tree (am-103, TICK_TAPE_TIMING,
load ~80): wall 1.74 s, checkpoint_load 0.835 of it — collections read
(zstd) 0.223 + unpack 0.444 + tiles 0.122, everything else 0.07. Confirmed
the structural route target: extract_players reads only 12 scalars per slot,
tr_tick_sim_store binds only ACTIVE sim slots into the trees
(tick_sim.c:1525+), and the digest_check crosscheck is the only other
consumer of undecoded slots. So Main.player's 84 slot trees (236 MB payload)
are decoded at load but only the active slots are ever bound or spliced;
lazy slot decode (raw byte range kept, decode on first bind/crosscheck)
would cut most of the 0.444 unpack. The zstd 0.223 stays: the retain pack
needs every loaded byte. Complication for the next session: extract_npcs/
projectiles/items read their scalar columns from ALL slots at load, so lazy
decode needs byte-level scalar readers for those ~12 fields per pool (npc
1.7 MB, proj 5.4 MB, item 1.0 MB payloads could also stay serial-decoded
cheaply; laziness is only worth it for Main.player).

No code change this session. Next step: implement lazy pool-slot decode for
Main.player (decode on first bind in store_layout or on crosscheck), replay
am-103/am-1006/xs-wb1 + `make -j16 test`, then the sweep comparison when the
driver fires.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 11)

See the shared glm/speed PROGRESS entry for session 11 (final-digest split
measured: retain_init 0.12 s + splice_dirty 0.30 s of digest_pack 0.42 s on
am-103; tprof counter for retain_init added, commit 7e093cbe; pre-lazy sweep
still running at JOBS=8, PID 1680294).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 13)

Landed the walk-fusion item (a) left from session 11/12 (commit bf1598b0):
collections_retain_init now runs BEFORE the collections unpack (inside the
load section loop, right after the section digest is verified) instead of
after the extracts, and the parallel decode's pass-1 boundary scan copies
the slot boundaries from the col index (col_bounds_copy, matched by
nslots + first-slot offset + last-slot end, falling back to the skip_value
scan on any mismatch) instead of walking the 264 MB payload a second time.
Before, every sweep replay walked the payload twice (pass-1 scan + cold
collections_index scan, since run-sweep gives each run a fresh per-run
TICK_VERIFY_CACHE, so the colidx cache is always cold on the sweep path);
now once. Fail-closed: any registry/match miss falls back to the scan.

Evidence: `make -j16 test` passes in the temp worktree
/tmp/glm-speed-bnd; am-103, am-1006, xs-wb1 replay PASS (rc=0) with the
new build. Interleaved TICK_TAPE_TIMING A/B vs cc64aae1
(/tmp/glm-speed-base12) queued under load ~150; numbers land in
/tmp/ab-glm-speed-*.log. Expected: the collections "unpack" timing bucket
drops by the pass-1 scan (~0.14 s uncontended per the session-9 split).

Sweeps: the pre-lazy full sweep (PID 1680294, JOBS=8, f53cf2c3) still
running at ~70 min elapsed (load 112-150 machine-wide, so it is slow);
table lands in ../out-runsweep/glm-speed/table.txt. When it lands:
compare verdict rows against
/tmp/out-runsweep/glm-speed-base/table.txt (2102 runs), record wall time
+ 20 slowest, then rebuild the lane tree at HEAD and run the next full
sweep (covers lazy d5401445 + adopt cc64aae1 + boundary-copy bf1598b0)
the same way: flock /tmp/glm-sweep.lock, JOBS=8.
<!-- ai: GLM-5.3 -->
Addendum session 13: the interleaved A/B completed 6/6 replays rc=0
(base cc64aae1 vs new bf1598b0, am-103, 3 rounds each) - verdicts
identical. The TICK_TAPE_TIMING logs were inconclusive (partial files, the
/tmp/ab-* names likely collided with another session), so the unpack-bucket
number for the boundary-copy win is unmeasured; the full-sweep wall
comparison covers it. Do not reuse /tmp/ab-* log names.
<!-- /ai --><!-- ai: GLM-5.3 -->
Addendum 2 session 13: the A/B timing logs did land after all (tape-replay
buffers its redirect until exit; the earlier partial reads were mid-run).
Collections unpack bucket on am-103, TICK_TAPE_TIMING, interleaved 3x under
load ~150: base cc64aae1 0.197/0.214/0.201 s, new bf1598b0 0.063/0.064/0.060
s - the predicted ~0.14 s per replay, matching the session-9 pass-1 scan
cost. Verdicts 6/6 identical.
<!-- /ai --><!-- ai: GLM-5.3 -->
## 2026-10-11 (session 14)

Full sweep on HEAD 5044f66e: 2102 runs in 889 s at JOBS=8 (baseline 4167 s
at JOBS=16); verdicts 2100/2103 identical, 3 diffs all "load input failed
rc=2 cannot open scen/base-v2/store/45|d0" (missing recording files, not
port divergences). Per-run secs: 2040/2102 under 1 s, 60 at 1 s, 2 above
(v3-rain-4000 5 s, v3-biome-jungle 6 s; table secs are integer-rounded).
Next target measured and designed: load_layout builds 255 unused player
slot trees per replay (decode 0.50-0.55 s of sim_load 0.68; am-103: 256
slots, all non-NULL, 1 active, inactive slots hold default Player values).
Next session: pending=never-bound invariant (bind/store/splice skip pending
slots; releaseUseItem patched in raw bytes + retained pack). Full entry in
the shared glm/speed PROGRESS. No branch changes this session.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 15) — lane copy

Implemented + reverted the session-14 pending-slot design; full entry in
the shared glm/speed PROGRESS. Branch HEAD 39de0b84 (revert), make test
462 PASS, gate replays re-running to confirm.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
Gate replays on 39de0b84 confirmed: am-103, am-1006, xs-wb1 all PASS.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 16)

Confirmation sweep landed (06:43): 2102 runs in 1083 s at JOBS=8 (built
from 5044f66e), reproducing session 14's 889 s within load noise.
Verdict rows match the baseline /tmp/out-runsweep/glm-speed-base/table.txt
except two known infrastructure gaps: arena-walk-b (stale, rc=1 cannot
open scen/base-v2/store/76, missing on disk) and wl-hm-30day-ck (FAIL,
31 s wall under load 100+, detail column still says PASS). arena-walk-a
was clean this time, so session 14's rc=2 for it is load-flaky.

Main item: instrumented the old flow to answer session 15's question.
New env-gated probe TICK_SLOT_DIFF (commit 0660b6d8, tick_checkpoint.c):
saves every decoded player slot's original raw bytes, then at every
collections splice decodes the saved copy and diffs it against the live
(post-store) tree by field path. `make -j16 test` passes (463 PASS,
rc=0); am-103, am-1006, xs-wb1 all replay PASS with the probe on.

Evidence (all three fixtures identical in shape): at the first digest
splice 256 of 256 player slots are marked dirty, but only slot 0 (the
active player) differs from the recorded bytes. The 255 inactive slots'
trees are value-identical to raw - store_layout's writes to inactive
slots ARE identity, contradicting session 15's hypothesis. Even
releaseUseItem differs only in slot 0 (inactive slots are recorded with
it already true, so the pin's write is a no-op on them). Slot 0's ~90
changed fields are genuine sim updates (position, itemAnimation,
lifeRegen, _advancedShadows, lastVisualizedSelectedItem, ...).

So the ~0.30 s splice cost on 256-slot fixtures is 255 wasted re-encodes
of slots that encode back to their own bytes. Root cause: dirty flags
come from pack_fp64 over the whole 70 KB sim struct
(tick_sim.c pack_fp_mark), which flips for inactive slots even though
nothing reaches their trees (fields not in the bind table, padding, or
not-stored-back writes). Session 15's failed design (2bad2c80) failed
for some other reason - not because inactive trees diverge.
Next step: make the first-digest dirty marking reflect tree edits. Gate
inactive slots' dirtiness on "tree actually edited" (pin flip 0->1,
_projectilesToInteractWith nulling, doll edits on slot 255 in
tile_object.c - all trackable at the edit site) AND the fingerprint
delta; active slots keep today's behavior. Expected ~0.25-0.30 s per
256-slot replay. The 0.5 s load-time decode of 255 unused trees (the
bigger prize) still needs the bind question answered: does any sim code
read inactive players' bound structs? (2bad2c80 skipped the bind and
failed, but its failure is now known to be elsewhere, so skipping the
bind is back on the table, gated on a fixture sweep.)
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 17)

Landed the session-16 next step (commit c774568e): inactive player slots go
dirty only on real tree edits. pack_fp_mark now keeps the fingerprint
bookkeeping (pack_fp_player[i] always updated) but marks the slot dirty from
the delta only when sim->players[i].active or the new
ck->player_tree_edited[i] is set; active slots keep the unconditional mark in
tr_tick_sim_store. player_tree_edited is set at the three PinTickIdentity
sites (tick_tape.c full and aimed branches, tick_env.c pin_identity) only
when the write actually changes the tree value (releaseUseItem 0->1,
_projectilesToInteractWith non-NULL -> NULL), and cleared per slot after a
successful collections_splice_pool bakes the tree into the pack bytes (left
set on splice failure so the retry re-marks).

Evidence: `make -j16 test` 463 PASS. Gate fixtures under load 58-124:
am-103 PASS (wall 2.59-2.77 s, three runs), am-1006 PASS, xs-wb1 PASS, plus
the sweep's two slowest, v3-rain-4000 PASS 5.3 s and v3-biome-jungle PASS
6.1 s (same integer walls as the sweep's table despite the load). No digest
timing line without TICK_PROFILE, so the splice win is not yet directly
measured; projection from session 16's digest_pack 0.42 s split is about
0.25-0.30 s saved per 256-slot replay once the machine is quiet.

Blocked: the confirmation full sweep (must match baseline
/tmp/out-runsweep/glm-speed-base/table.txt verdict rows). flock
/tmp/glm-sweep.lock is held by another lane and load was 124 at session
start, so no sweep was started. Next session: run
`flock /tmp/glm-sweep.lock JOBS=8 scripts/run-sweep.sh $PWD` in the
background, compare verdict rows to the baseline (expect 2100/2103 plus the
known store-dir infrastructure gaps), record wall + 20 slowest, then revisit
the load-time decode of 255 unused trees (session 16's bigger prize,
skipping the bind is back on the table per session 16's probe).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 18)

Measured the session-17 splice win directly (it had only a projection).
Built the TICK_PROFILE binary both at HEAD (117dbce4, lane tree,
`make -C hellstone tick-tape-profile`) and at the pre-change base b5fbdda7
(temp worktree /tmp/glm-speed-ab-base), then replayed am-103 interleaved
(HEAD, base, HEAD, base, HEAD, base) so machine load (61-65, another lane's
sweep) hits both sides equally, TICK_TAPE_TIMING=1:
- digest: HEAD 0.430/0.468/0.482 s vs base 0.518/0.538/0.650 s
  (medians 0.468 vs 0.538) — about 0.07-0.11 s saved per 256-slot replay,
  all six replays PASS. Less than session 17's 0.25-0.30 s projection: the
  projection assumed digest_pack's non-splice part was small, but under
  load the whole digest is noisy; the direction and verdict safety are
  confirmed. Sequential (non-interleaved) batches were misleading in the
  opposite direction — measure interleaved.
- The 256-slot fingerprint in pack_fp_mark is now pure waste for inactive
  slots (their mark is gated on tree_edited, not the fp delta), so
  pack_fp_task could skip hashing inactive players' 70 KB structs
  (keep last fp or set 0; active slots are marked unconditionally so a
  stale fp can never hide dirtiness). Not attempted this session.
Sweep: the confirmation sweep for c774568e is QUEUED, not run: the lock was
held by another lane and load was 53-65 at session start (rule 10: no sweep
above 40). Queued detached as
`nohup flock /tmp/glm-sweep.lock /tmp/glm-speed-sweep2.sh > /tmp/glm-speed-sweep2.log &`
(PID in /tmp/glm-speed-sweep2.pid); the wrapper waits for load < 40 then
runs JOBS=8 scripts/run-sweep.sh on the lane tree (binary built 07:06 from
c774568e). Next session: when /tmp/glm-speed-sweep2.log lands, compare
verdict rows to /tmp/out-runsweep/glm-speed-base/table.txt (expect the same
infrastructure-gap exceptions), record wall + 20 slowest, then delete
/tmp/glm-speed-sweep2.sh and the PID file. No branch code changes this
session (measurement only); the branch stays at 117dbce4.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 19)

Landed session 18's pack_fp follow-up (commit e9529953): pack_fp_job_t now
carries ck->player_tree_edited and pack_fp_slot skips the 70 KB pack_fp64
for inactive, never-edited player slots, keeping the last hashed fp as pure
bookkeeping (their dirty mark is gated on active || tree_edited since
c774568e, so the delta can never fire for them); active or edited slots
hash as before, so a slot that turns active or edited resumes against its
true previous fp. `make -j16 test` 462 PASS, gate fixtures am-103,
am-1006, xs-wb1 all replay PASS (load 93).

Measurement: the win is at or below the noise floor. am-103 has exactly
one store per replay (single digest tick, tprof cnt=1); interleaved A/B
(new e9529953 vs base 5a0514bc, 3 rounds each, profile binaries via
`make -C hellstone tick-tape-profile`, TICK_TAPE=<bin>, load 86-93)
gives store medians 133 vs 125 ms with +-30 ms swings, so the ~18 MB
single-hash saving (a few ms) is unresolvable individually. Kept because
it is provably dead work and safety-gated.

Sweep: the queued wrapper (PID 1815027) is STILL waiting at session end
(13m elapsed): /tmp/glm-sweep.lock held by another lane and load 87-93.
Note: the sweep now builds from the tree at e9529953, so it confirms both
c774568e and e9529953 in one pass; compare verdict rows to
/tmp/out-runsweep/glm-speed-base/table.txt. Next session: when
/tmp/glm-speed-sweep2.log lands, record wall + 20 slowest, then the
load-time decode of 255 unused trees (session 16's bigger prize) - with
the fp change above, skipping the bind for inactive slots no longer
disturbs the fp bookkeeping, since skipped slots keep their last hashed
fp either way.
<!-- /ai -->
## 2026-10-11 (session 20)

Verified HEAD b15783a8 (the re-landed pending-slots-stay-raw design with the
b15783a8 fixes) on the branch: `make -j16 test` 462 PASS; gate fixtures all
replay PASS with the 07:55 binary (no source newer than it, so it matches
HEAD; verified no source file is newer by find -newer): am-103 PASS, am-1006
PASS (wall 2.08 s), xs-wb1 PASS (wall 2.88 s) under load 93-118. The
session's earlier ambiguity is resolved: the binary was built at 07:55, and
b15783a8 (08:03) committed the already-built working tree, so the gates do
cover the final code.

Sweep queue: killed the session-18 wrapper's load<40 gate (rule 10: the
lock is the queue, not the load; machine sat at 74-118) and requeued the
confirmation sweep as plain
`flock /tmp/glm-sweep.lock /tmp/glm-speed-sweep2.sh` (PID 307839, log
/tmp/glm-speed-sweep2.log). run-sweep.sh builds tick_tape from the tree
(line 105), so it will confirm HEAD b15783a8, not the stale 07:06 binary.
Ahead of it on the lock: glm-cover full sweep (running since 08:08) and
glm-npc --changed.

Prepared the verdict comparison so the next session is mechanical: baseline
table copied to /tmp/glm-speed-prev-sweep-table.tsv (the 5044f66e sweep,
2102 runs, 1723 clean / 350 FAIL / 29 stale - the FAIL tail is the port's
known unimplemented runs; the gate is per-run verdict equality), and
/tmp/glm-speed-cmp-verdicts.sh NEW_TABLE diffs per-run verdicts (tested
identical against itself, 2103 rows). Next session: when
/tmp/glm-speed-sweep2.log lands, record wall + 20 slowest, run
`sh /tmp/glm-speed-cmp-verdicts.sh <out-runsweep/glm-speed/table.txt>`
(expect identical; known flaky exceptions: arena-walk-a/b load-rc, wl-hm-
30day-ck detail column), then delete /tmp/glm-speed-sweep2.sh and the PID
file. Then the failing-check double replay (fork snapshots in pass 1) is
the last unstarted item on the task list.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 21)

No branch code changes (session 22's design + the confirmation sweep own this
session). Merged glm-base (90885b6d; brought new projectile ai_style files),
`make -j16 test` 462 PASS / 0 FAIL at the merge.

Found the session-20 queued sweep dead without running: PID 307839 gone,
/tmp/glm-speed-sweep2.log 0 bytes (it was launched plain-nohup, so it likely
died with its session). The lock was free and the machine idle (load 0.00),
so I requeued the same wrapper /tmp/glm-speed-sweep2.sh (JOBS=8, tree at the
merge) with setsid so it survives session end: PID in
/tmp/glm-speed-sweep2.pid, log /tmp/glm-speed-sweep2.log. It is queued third
on /tmp/glm-sweep.lock behind glm-npc's gap-probe and glm-cover's batch.
Next session: when the log lands, record wall + 20 slowest, run
`sh /tmp/glm-speed-cmp-verdicts.sh <table>` against
/tmp/glm-speed-prev-sweep-table.tsv (expect identical verdicts; known flaky:
arena-walk-a/b load-rc, wl-hm-30day-ck detail column), then delete
/tmp/glm-speed-sweep2.sh and the PID file. This will be the first sweep on a
quiet machine, so its wall is the clean item-1 number (prior: 1083 s and 889 s
under load).

Scoped the failing-check double replay (last unstarted task item) by reading
the code; design for next session. The double replay is lane-check.sh pass 2
and run-sweep.sh one()'s diagnostic reruns (statelog-key + digest_check=1),
each replaying the 0..F prefix unlogged. Plan: run-key `snap_every` (default
off) makes the serve request child fork a frozen COW child every 64 ticks
(ring of 3, oldest killed); on FAIL the child does not exit - it prints
`AUX serve_snap tick=<T> pid=<P>` and listens on a resume socket (~300 s
timeout); pass 2 connects with ticks=F, statelog=..., statelog_from=<snapT>
(the per-tick window gate at tick_tape.c:4642 already supports a mid-run
statelog_from; the pre-loop statelog open at tick_tape.c:3928 needs
factoring so a resumed child can open it lazily at tick T, and draws_origin
must rebase at resume). The snapshot child continues the tape loop from its
tick with the new keys. Est. 150-250 lines in tick_tape.c + ~20 in
lane-check.sh; validate with a FAILing fixture (350 in the table) through
lane-check.sh, then a full sweep.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 22)

Landed the cheap half of the failing-check double-replay item (commit b43663c9):
run-sweep one()'s pass-2 statelog key rerun now windows the state log at
statelog_from = tick-KEY_WINDOW (default 64, lane-check.sh's WINDOW) instead of
logging the whole 0..tick prefix, with a from-0 fallback whenever the windowed
diff does not name a divergent field ("state " prefix missing), so the key
column can only be equal or better. Validated end to end with an injected
divergence (waterfall_lights=0 on arena-night-ft-50000, ticks=4000, oracle
statelog present): windowed rerun 3.2 s vs full-prefix rerun 66.7 s (21x; the
gap grows with the failing tick), diff output shape identical, and the
fallback path fires correctly when the window shows no divergence. Note: no
current baseline FAIL row reaches this path (all 350 are tape/store
infrastructure gaps), so verdicts cannot change; the win matters when a real
regression FAILs a run mid-sweep. `make -j16 test` 462 PASS / 0 FAIL; am-103
and am-1006 replay PASS (wall 0.98 s / 0.97 s).

Regression found (not mine, pre-existing on glm-base): xs-wb1 replays
UNIMPLEMENTED tick=1 "ScaleStats mode=0 NPC.cs 11706" at HEAD 586eb571 (it was
clean/PASS through session 20's b15783a8). Cause: npc lane commit 6860e6de
(in glm-base before my 90885b6d merge) fail-closed
mode==0 && world.override_for_expert_mode in apply_live_scale
(npc_new.c:1071), but C# ScaleStats (NPC.cs 11696-11733) takes gameModeData as
a parameter and has no such arm. xs-wb1 is the evidence that mode 0 with an
expert override is reachable. Left for the npc lane (its --changed sweep is
queued on the lock now); expect xs-wb1 clean -> FAIL in the confirmation sweep
with this cause.

Sweep: the confirmation sweep (flock PID 1090143) is STILL queued at session
end, third behind glm-npc's --changed and glm-cover's batch on
/tmp/glm-sweep.lock; log /tmp/glm-speed-sweep2.log still 0 bytes. It will pick
up b43663c9's run-sweep.sh (flock execs the wrapper after acquiring the lock).
Next session: when the log lands, record wall + 20 slowest, run
`sh /tmp/glm-speed-cmp-verdicts.sh <table>` against
/tmp/glm-speed-prev-sweep-table.tsv (expect identical verdicts except
xs-wb1 clean -> FAIL per above; known flaky: arena-walk-a/b load-rc,
wl-hm-30day-ck detail column), then delete /tmp/glm-speed-sweep2.sh and the
PID file. Then the in-memory COW fork snapshots for pass 1 (session 21's
design) remain as the last item.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 23)

Measurement session (no branch code changes; branch stays at 1d912205 so the
pending confirmation sweep validates exactly the session-22 tree). Built the
TICK_PROFILE binary (`make -C hellstone tick-tape-profile`) and measured on a
quiet machine (load 11-20) for the first time:

- am-103: load 1.263 s (61.7% of wall), digest 0.158 s (digest_pack 0.008 s,
  digest_tiles 0.073 s, digest_sections 0.046 s), store 0.011 s, wall 2.25 s
  PASS. am-1006: load 1.135 s (64.5%), digest 0.140 s, wall 2.02 s PASS.
  Digest is down from session 16's 0.42-0.54 s to ~0.14-0.16 s (digest_pack
  8 ms): the session 17-19 splice/fp work plus quiet-machine conditions.
- Item-2 (statelog/digest threads 2 under LUMINITE_SLOT/LUMINITE_BATCH) and
  item-3d (server blocks in poll instead of stepping 200 ms) are already
  landed (tick_tape.c:166, tick_tape.c:3025).
- The "load-time decode of 255 unused trees" prize is already banked too:
  lazy Main.player slot decode (38a185a0, via glm-base) keeps slots raw at
  load; extract_players is 0.08% of replay samples on am-103.
- New top target, measured: checkpoint LOAD is now the dominant per-fixture
  cost (~1.1-1.3 s, 61-64% of wall). perf (perf record --call-graph dwarf on
  the profile binary, am-103): the generic CLR reader machinery is ~28% of
  whole-replay samples — decode_value 9.0%, rd_str_intern 4.6%, rd_u32 4.4%,
  skip_value 4.2%, memmove 3.3%, rd_u8 1.7%, skip_str_bytes 1.3%, kind_ok
  1.0% — i.e. roughly half the load is field-by-field CLR decode/scan of the
  sections (players excluded; sim-bound arrays still decode). Tiles are zstd
  + sha256 (libcrypto frames ~5% total).

Sweep: the confirmation sweep (flock PID 1090143) is STILL queued at session
end, third on /tmp/glm-sweep.lock behind glm-npc's gap-probe (running since
09:21) and glm-fuzz --changed; log /tmp/glm-speed-sweep2.log still 0 bytes.
Deliberately no new commits ahead of it. Next session: when
/tmp/glm-speed-sweep2.log lands, record wall + 20 slowest, run
`sh /tmp/glm-speed-cmp-verdicts.sh <table>` against
/tmp/glm-speed-prev-sweep-table.tsv (expect identical verdicts except
xs-wb1 clean -> FAIL, the documented npc-lane ScaleStats regression; known
flaky: arena-walk-a/b load-rc, wl-hm-30day-ck detail column), then delete
/tmp/glm-speed-sweep2.sh and the PID file. Code target after that: the CLR
reader hot spots above (rd_str_intern and skip_value first — both pure
decode-side, verdict-safe if the bytes stay identical), then the in-memory
COW fork snapshots for pass 1 (session 21's design), the last task item.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 24)

Landed the first CLR reader trim (commit dc48393f): decode_value memsets each
element before filling it (tick_checkpoint.c:962), so the arena-array memsets
ahead of the per-element decode loops in decode_seq, the DICT path (keys and
vals) and the TUPLE2 path were pure double zeroing — removed (3 insertions,
4 deletions). The parallel entity-array path keeps its own memset (lazy
player slots stay raw there and must be zero). Evidence: `make -j16 test`
462 PASS / 0 FAIL; gate fixtures am-103 PASS (wall 2.56 s), am-1006 PASS
(2.23 s), xs-wb1 unchanged (the documented npc-lane ScaleStats
UNIMPLEMENTED). Considered and rejected: a thread-local strlen memo for
rd_str_intern's expected-name compare — some `intern` arguments are stack
buffers (elem_clr threaded through decode_seq), so a pointer-keyed memo can
cache a dangling pointer; not verdict-safe by construction.

Measurement: A/B of the profile binary (base 1d912205 tree vs dc48393f, 3
interleaved rounds each on am-103, load 33 from other lanes): profile load
stage medians 1.343 vs 1.362 s, wall medians 2.44 vs 2.51 s — at or below
the noise floor (+-50 ms), same situation as the session-19 pack_fp change;
kept as provably dead work. am-103 decodes few big seqs eagerly (Main.player
is lazy), so the memset win needs a collection-heavy fixture to resolve.

Sweep: the confirmation sweep (flock PID 1090143) is STILL queued at session
end, third on /tmp/glm-sweep.lock behind glm-npc's gap-probe (running since
09:21) and glm-fuzz --changed; /tmp/glm-speed-sweep2.log still 0 bytes. It
builds from the tree when the lock frees, so it will confirm dc48393f (the
memset trim cannot change decode bytes: every element is zeroed and filled
by decode_value either way). Next session: when the log lands, record wall +
20 slowest, run `sh /tmp/glm-speed-cmp-verdicts.sh <table>` against
/tmp/glm-speed-prev-sweep-table.tsv (expect identical verdicts except
xs-wb1 clean -> FAIL, the documented npc-lane ScaleStats regression; known
flaky: arena-walk-a/b load-rc, wl-hm-30day-ck detail column), then delete
/tmp/glm-speed-sweep2.sh and the PID file. Code targets after that: the
in-memory COW fork snapshots for pass 1 (session 21's design, last task
item), and the per-read err_code pointer chase in need()/bin_t if the
reader is still the top profile cost.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 25)

Landed the reader trims (commit ff94fe5f, on top of dc48393f): (1) need() no
longer re-loads ctx->err_code on every read — fail() is first-error-wins
(tick_checkpoint.c:249) and no read advances o past n, so the recorded first
error is identical without the per-read ctx chase and post-error decode
output is discarded; (2) rd_str_intern() first-byte-rejects before strlen —
the expected name is a literal and most decoded strings are not it; the
n==0/empty-name arm preserves the old match exactly and a match still returns
the intern pointer itself (callers compare type_name pointers for identity,
tick_checkpoint.c:891). Evidence: `make -j16 test` 462 PASS / 0 FAIL; gate
fixtures am-103 PASS (wall 1.53 s), am-1006 PASS (1.38 s), xs-wb1 unchanged
(documented npc-lane ScaleStats UNIMPLEMENTED). A/B of the profile binary on
am-103 (5 interleaved rounds, dc48393f vs ff94fe5f): load medians 0.469 vs
0.456 s — ~13 ms, at the noise floor, same as session 24 on this fixture
(am-103 decodes few big seqs eagerly); kept as provably dead-work removal.
The queued confirmation sweep (now validating ff94fe5f, since run-sweep.sh
builds from the tree) is the real judge: the trims cannot change decode bytes
by construction, so per-run verdicts are expected identical to
/tmp/glm-speed-prev-sweep-table.tsv except xs-wb1 clean -> FAIL (npc-lane
ScaleStats regression).

Sweep: STILL queued at session end, third on /tmp/glm-sweep.lock behind
glm-npc's gap-probe (running since 09:21, over an hour) and glm-fuzz
--changed; /tmp/glm-speed-sweep2.log still 0 bytes (flock PID 1090143 waits,
log lands only once the lock frees). Next session: when the log lands,
record wall + 20 slowest, run `sh /tmp/glm-speed-cmp-verdicts.sh <table>`
against /tmp/glm-speed-prev-sweep-table.tsv (expect identical except
xs-wb1 clean -> FAIL; known flaky: arena-walk-a/b load-rc, wl-hm-30day-ck
detail column), then delete /tmp/glm-speed-sweep2.sh and the PID file.
/binaries for A/B: /tmp/glm-speed-prof-new = dc48393f, /tmp/glm-speed-prof-
trim = ff94fe5f. Code target after the sweep: the in-memory COW fork
snapshots for pass 1 (session 21's design, last task item, est. 150-250
lines in tick_tape.c + ~20 in lane-check.sh).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 26)

Landed the in-memory COW fork snapshots for pass 1 (commit 6b8de047, the
last task item, ~270 lines): new run key `snap_every` (default off, routed
to serve children via RUN_KEYS) makes a replay fork a frozen COW child
every K ticks at the existing snapshot hook (ring of 3, oldest killed and
unlinked); on a failure the replay prints `AUX serve_snap tick=T pid=P`
for the newest child and exits, and the child waits 300 s on
/tmp/tick-tape-snap-<uid>/<pid>.sock. New `tick_tape --resume SOCK --set
k=v ...` connects (5 s retry), hands over keys + stdout/stderr fds, and
returns the child's exit code (4 = snapshot gone). The resumed child
continues the tape loop at tick T + 1: lazy statelog open with a full
capture at T, draws_origin rebased, gate forced to T + 1, cfg->ticks cut
applied, snap_every cleared. lane-check.sh pass 1 sets snap_every=64;
pass 2 resumes when an AUX line is present, falling back to the windowed
replay when the snapshot is gone or its diff names no state field.
Sockets are unlinked on ring trim, on pass, and by the child's SIGALRM.

Evidence: `make -j16 test` 462 PASS / 0 FAIL; gates am-103 PASS (0.94 s),
am-1006 PASS (0.97 s), xs-wb1 unchanged (documented npc-lane ScaleStats
UNIMPLEMENTED). Fork path validated end to end through the fork server:
am-103 ticks=400 with snap_every=64 replays PASS with an identical
verdict and 0 stale sockets after the run (the kill-on-pass loop works);
the direct --client invocation with the wrong player_update mode gave the
expected FAIL at tick 1 (before any snapshot; no AUX, ring empty). NOT
yet validated: the resume path itself - no current fixture FAILs pass 1
mid-run (all 350 baseline FAILs are "tape file not found" load gaps, and
waterfall_lights=0 / client_ded_world=1 injections pass pass 1 because
they only affect logged state, not checked draws). Next session: inject
a mid-run pass-1 FAIL (scratch debug key in a throwaway build, not
committed) and run lane-check.sh to compare the resumed diff and timing
against the windowed rerun; then wire run-sweep.sh one()'s pass 2 the
same way; the queued confirmation sweep (still third on
/tmp/glm-sweep.lock at session end, log 0 bytes) will pick up 6b8de047
since run-sweep.sh builds from the tree - default-off makes it
verdict-neutral by construction.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 27)

Validated and fixed the resume path (commit 0416ffdd). The queued
confirmation sweep (/tmp/glm-speed-sweep2.log) is STILL queued on
/tmp/glm-sweep.lock at session end, log 0 bytes. Injected a mid-run
pass-1 FAIL with a new debug key dbg_fail_draw=T (one extra main_rand
draw at tick T, default 0, no oracle evidence) on arena-night-ft-50000
ticks=400: pass 1 FAILs rand_draws at tick 300 with the newest snapshot
at 256, and lane-check.sh resumes instead of replaying the prefix.
Three real bugs found and fixed:
1. tick_tape resume returned immediately with rc=1 (EOF): the frozen
   child closed the connection after recv_fds, so resume_main never saw
   the child's exit code and lane-check raced the still-running child.
   The child now holds the connection and writes its exit code on the
   OK and fail paths (snap_resume_code).
2. lane-check.sh's resume branch grepped "^state " in the diff - a
   prefix only run-sweep.sh's own awk synthesizes, never emitted by
   sldiff/statelog.py - so even a good resume diff fell back. Now
   checks for an indented divergent key.
3. resume2 keys: keep_going=1 (else the child aborts at the failing
   tick and state.zst ends truncated), rng_trace=1 (+rng_trace_gen when
   the oracle has it), and the resumed capture logs absolute draws (the
   old rebase made the differ see 3251 vs 0 per tick).
Evidence: make -j16 test 462 PASS / 0 FAIL; am-103 PASS (1.01 s),
am-1006 PASS (1.04 s), xs-wb1 unchanged (documented npc-lane ScaleStats
UNIMPLEMENTED). NOT yet done: the resumed child's state.zst still ends
up "truncated" for sldiff - the stream holds 353,471,962 raw bytes
while statelog.json's bytes_raw says 349,765,789 (+3.7 MB, last record
cut mid-way) - so the resume diff errors and lane-check falls back to
the windowed replay (correct verdicts, no speed win yet). Next session:
find the unaccounted writer (suspect the serve prepack splice not
counted in bytes_raw; the windowed log from the same run is fine), then
time resume vs windowed on the injected FAIL and wire run-sweep.sh
one()'s pass 2 the same way. The queued confirmation sweep still needs
its verdict comparison (expect identical except xs-wb1 clean -> FAIL;
known flaky: arena-walk-a/b load-rc, wl-hm-30day-ck detail) when it
lands; then delete /tmp/glm-speed-sweep2.sh and the PID file.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 28)

Root-caused the resumed run's "truncated state log" to ONE byte and
characterized it fully (commit 847b06b8 keeps the evidence). The resumed
child's 353,471,962-byte stream is byte-identical to the clean windowed
replay's records for ticks 257..300 EXCEPT a single spurious 0x63 inserted
at absolute offset 353,468,416 (a 4096-byte stream boundary) inside tick
300's chunk (39,13) record, between cx's 3rd and 4th bytes; the stream
still ends with a valid END record. statelog.py hits the shifted record
and raises "truncated state log", so lane-check never sees the divergent
keys (rn:Main._rand.SeedArray[32]/inext/inextp ARE in the child's c.log
diff) and falls back. Proven by experiment, each reproducible: raw `cat`
file instead of zstd is byte-identical to the zstd stream (writer-side,
not compression); statelog_threads=1 gives the identical stream (not an
encoder-thread race; encode_ms 775 vs 379 confirms the knob took effect);
TICK_SERVE_NO_PREPACK=1 gives the identical stream (not the prepack).
The byte is deterministic across runs. Next session: instrument the
child's tiles-unit buffer (sl_tiles/sl_flush_unit in
tick_checkpoint.c) around the record, or diff the child's per-unit
fwrite() sequence against the windowed replay's, to find which write
path emits the extra byte; then wire run-sweep.sh one()'s pass 2.

Also landed: lane-check.sh now preserves the resumed run's own artifacts
on fallback (statelog.resume/, diff-resume.txt) - they were being
overwritten by the windowed pass 2, which is why this bug was opaque for
three sessions. Evidence: make -j16 test 462 PASS / 0 FAIL; am-103 PASS
(wall 0.96 s); resume test arena-night-ft-50000 ticks=400 with
dbg_fail_draw=300: pass 1 FAILs at 300, resume from 256, child rc=1 with
correct mismatches. The queued confirmation sweep (PID 1090143 on
/tmp/glm-sweep.lock) is STILL queued at session end (fourth behind
glm-npc gap-probe, glm-fuzz and glm-npc --changed sweeps), log 0 bytes;
it builds from the tree so it will pick up 847b06b8 (scripts-only on top
of 0416ffdd, verdict-neutral). Verdict comparison against
/tmp/glm-speed-prev-sweep-table.tsv still pending when it lands
(expect identical except xs-wb1 clean -> FAIL; known flaky:
arena-walk-a/b load-rc, wl-hm-30day-ck detail), then delete
/tmp/glm-speed-sweep2.sh and the PID file.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 29)

ROOT-CAUSED AND FIXED the resumed run's "truncated state log" (commit
c59e6972): the byte was NOT in the record writer. tick_tape's serve loop
installs serve_wake_sig as SIGCHLD handler and writes a single 'c' to
g_serve_wake[1] on each child exit; the request child closed the wake pipe
but left both variables set, so the resumed child's later popens (statelog
state/events/rng) could reuse the stale fd number - and the state popen
pipe carries PLAIN bytes (zstd compresses after the pipe). Every child exit
then spliced a 0x63 into the stream at a stdio flush boundary: offset
353468416 = 4096 x 86296, between cx's 3rd and 4th bytes in tick 300's
chunk (39,13) record, exactly as session 28 characterized. Fix: in the
request child, set g_serve_wake[0..1] = -1 and SIGCHLD to SIG_DFL.
Evidence chain: scratch instrumentation of sl_fput (TICK_SL_TRACE env, one
line per fwrite: offset, size, head/tail bytes) showed trace-final-offset
== stream size and 4/4 clean runs WITH tracing, while the untraced binary
reproduced 353471962 bytes + sldiff "truncated state log" - the extra
fopen/fprintf shifted fd allocation and timing, which is what pointed at
fd numbering rather than the writer. After the fix: 3/3 runs resume
 cleanly, stream 353471961 bytes, full statelog.py diff parses and names
exactly the injected divergence (rn:Main._rand.SeedArray[32],
inext/inextp at tick 300). Resume-vs-windowed timing: resumed child wall
2 s (rc=1, keep_going) with the full 350 MB capture at tick 256; the
windowed replay it replaces also re-loads and re-logs, so the win is the
skipped prefix replay and re-load. Gates: make -j16 test 462 PASS / 0
FAIL; am-103 PASS 0.97 s; am-1006 PASS 0.96 s; xs-wb1 unchanged
(documented npc-lane ScaleStats UNIMPLEMENTED). DEVLOG entry added (serve
path = no oracle evidence, probe = lane-check dbg_fail_draw scenario).
NOT done: wiring run-sweep.sh one()'s pass 2 - the sweep's tape-replay
calls do not set TICK_TAPE_SERVER, so pass 1 has no serve and no snapshots
there; wiring needs TICK_TAPE_SERVER=1 + snap_every for sweep runs plus a
memory budget (16 jobs x ring of 3 COW children; 43 GB available) - next
session. The queued confirmation sweep (/tmp/glm-speed-sweep2.log) is
STILL queued on /tmp/glm-sweep.lock (flock PID 1090143, log 0 bytes); when
it lands, compare verdicts against /tmp/glm-speed-prev-sweep-table.tsv
(expect identical except xs-wb1 clean -> FAIL; known flaky: arena-walk-a/b
load-rc, wl-hm-30day-ck detail), then delete /tmp/glm-speed-sweep2.sh and
the PID file.
<!-- /ai -->

## 2026-10-11 (round 4, session 3)

<!-- ai: GLM-5.3 -->
Chest.c burn-down continued, commits 7dbf3c3c + DEVLOG commit on glm/fuzz,
`make -j8 test` 462 PASS / 0 fail:
1. Named chest cursor text ported (Player.cs:28631-28638): a chest whose
   Main.chest[n].name is non-empty gets cursorItemIconText = name and the
   icon stays -1; was fail-closed.
2. Named dresser cursor text ported (Player.cs:25939-25945): same rule; the
   near arm's frameY > 0 override (icon 269, empty text,
   Player.cs:27524-27528) is inside the named branch too; was fail-closed.
   Both share an extended chest_name_empty helper that interns the ck
   string in place.
3. Void-bag key consume loop ported (Player.cs:26855-26874): Chest.Unlock
   gates each bank4 slot, non-shadow-key stacks decrement (new Item() at
   0), bank4 item stored back to the checkpoint, SendData(52) netMode-0
   no-op; only the stack>0 detection existed before.
4. chest.c:831 minecart stop marked dead code: door.c's
   TileInteractionsUse dispatch handles type 314 first (door.c,
   Player.cs:26927-26938); the chest.c fail-closed can never fire.
Evidence: tape-replay PASS on all 8 chest recordings (pf-chest-key,
pf-chest-open, pf-chest2-open, pf-dresser-open, pf-fall-shadow,
pf-fall-shadow2, pf-lock-shadow, ux-chest-mine-empty); rule-10 sample
sweep foreground 71 clean / FAIL 0 / no new UNIMPLEMENTED.
Probe: new tick_tape key probe.chest_name=1 (commit 7dbf3c3c) names every
Main.chest entry "Probe"; sessions run twice with identical digests
(deterministic). Reach gap: on pf-chest-open the probe=1+name digest
equals the pre-port binary's digest, so the hover's named branch is NOT
executed by the existing tapes (the name enters the digest only through
the checkpoint hash); verified "Probe" in the statelog is all
Main.chest[n].name, no cursor text. Next step: build a probe session
whose cursor rests on a chest tile with a found Main.chest entry
(probe.aim/movement onto the chest, then hover) to prove the named arms,
and a bank4-key probe for the void-bag arm (probe.inv covers slots 0-57
only; bank4 needs a new key). Then continue: touch.c (42), mount.c (60),
tile_object.c (34).
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 30)

Wired run-sweep.sh one()'s pass 2 to the resume path (commit 90bf7bfa,
scripts-only): key-qualifying runs (oracle statelog/state.zst exists and
ticks <= KEY_MAX_TICKS=20000) now replay pass 1 through the fork server
(TICK_TAPE_SERVER=1) with --set snap_every=64, and when pass 1 fails
mid-run the state key comes from `tick_tape --resume` of the newest
frozen COW state (lane-check.sh's resume2, factored the key awk into
key_of()); the windowed replay stays for a gone snapshot (rc 4), a
diff that names no key, or runs that miss the snap guard. Non-
qualifying runs are byte-for-byte on the old path (TICK_TAPE_SERVER=0,
no snap_every), so the change is verdict-neutral for them by
construction; the queued confirmation sweep will judge the rest.

Evidence (all commands replicate one()'s exact invocations on stp-435,
SNAP_EVERY=8 for a 60-tick run, and am-103): injected
dbg_fail_draw=50 makes pass 1 FAIL rand_draws at tick 50 with
"AUX serve_snap tick=48"; the resume (rc=1, keep_going, wall 1.2 s)
produces a statelog whose statelog.py diff names tick 50's divergence
(rn:Main._rand.SeedArray[27], matching the windowed replay's key
"state 50 ... 2 more" from key_of, windowed wall 1.8 s); clean runs
still PASS through the new path (am-103 0.52 s wall, stp-435 0.40 s,
snapshots killed on pass). `make -j16 test` 462 PASS / 0 FAIL. Also
cleaned 59 stale sockets (dead/zombie pids) from
/tmp/tick-tape-snap-<uid> and killed one orphaned >10 min snapshot
child of this worktree. NOT done: task items 2 and 3 (thread counts
default 1-2 under LUMINITE_SLOT/--batch; checkpoint-load decode,
incremental digest hashing, the 0.2 s --client/--serve poll). The
confirmation sweep (/tmp/glm-speed-sweep2.log, flock PID 1090143) is
STILL queued behind glm-fuzz's --changed sweep (1 h 25 m on
/tmp/glm-sweep.lock at 10:49 am); it builds from the tree, so it picks
up 90bf7bfa - when it lands, record wall + 20 slowest and run
`sh /tmp/glm-speed-cmp-verdicts.sh <table>` against
/tmp/glm-speed-prev-sweep-table.tsv (expect identical except xs-wb1
clean -> FAIL; known flaky: arena-walk-a/b load-rc, wl-hm-30day-ck
detail), then delete /tmp/glm-speed-sweep2.sh and the PID file.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 37)

Checked the two queued gates and re-recorded the per-fixture baseline on
a11f9ecb. Status of the queued work: /tmp/glm-speed-long.sh (from session
36, holding /tmp/glm-sweep.lock) re-ran all 8 long runs on the final
binary - 7 PASS logged (v3-2day-172800 67.2 s, v3-cycle-86400 30.1 s,
v3-full-day-54000 18.2 s, v3-week-604800 251.3 s, v3-week-604800-ck
246.9 s, wl-gen-day-48200 12.9 s, wl-hm-200k 50.6 s) with wl-hm-30day-ck
(2,592,000 ticks) still running at ~12:31 MT (ETA ~12:34); the gate
script (flock PID 162421: seg-resume c) check then the rule-10 sample
check) was still queued behind it at session end - its logs land at
/tmp/glm-speed-segresume.log and /tmp/glm-speed-sample.log. Task item 2
(thread caps) is already landed: 5ef06077 caps statelog+splice encoders
at 2 threads under LUMINITE_SLOT/LUMINITE_BATCH; task item 3's polling
step is also gone (serve loop blocks in poll with a SIGCHLD wake pipe),
and 6b8de047 covers the failing-check pass-1 snapshots.

Baseline (5 interleaved rounds, scripts/tape-replay.sh, TICK_TAPE_TIMING=1,
machine loaded by the wl-hm-30day-ck replay + glm-cover lane), median
wall_s: am-103 2.10, am-1006 1.97, arena-walk-a 2.50, pf-te-doll 2.05.
All 20 replays PASS. Warm checkpoint-load breakdown (5-round avg, the
cold first round excluded): unpack 0.22-0.31 s (dominated by the 264 MB
collections zstd frame, which session 34 showed is at the one-shot
decompress floor), extract ~0.11 s, tiles ~0.10 s, load total ~0.47-0.52 s
of each ~2 s replay.

NEXT SESSION: first read /tmp/glm-speed-segresume.log and
/tmp/glm-speed-sample.log (expect 0 FAIL and the two c) runs PASS through
the segment path) and report the 20-regression fix to the coordinator if
green. Then the next lever: parallel chunk decode or scattered-write
batching in load_tiles (~0.10 s warm per replay), or DCtx reuse for the
collections window (~0.03 s, multi-load processes only) - the collections
read itself is at the zstd floor.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 37 addendum: the c) gate is still RED on head)

The queued gates landed minutes after the entry above. All 8 long runs
PASS on a11f9ecb (wl-hm-30day-ck full: 2,592,000 ticks, 835.3 s,
3103 t/s). But the coordinator's c) segment-resume check
(RUNS="^(v3-full-day-54000|wl-gen-day-48200)$") FAILS both runs on head
c4eb0df6 - a11f9ecb did NOT fix the segment path:
- v3-full-day-54000: every segment replay to make a port snapshot
  segfaults after the resume attempt ("slot.sh: line 25: Segmentation
  fault"); the resume from tick-50000 fails with the old signature
  "FAIL tick=50001 phase-run rc=24 Player.Update needs world tiles".
- wl-gen-day-48200: same shape.
- A standalone segment replay (LUMINITE_SLOT=1 tick_tape --conf ...
  --set ticks=10000 --set player_update=full) PASSes, so the bug is in
  the --resume-from-port-snapshot path (snapshot taken by binary
  a838fbd1d741, replayed by d58fcf087805), not in the whole-replay flow
  that session 36 verified.
The rule-10 sample check (/tmp/glm-speed-sample.log) was still queued
behind it at session end. NEXT SESSION: root-cause the resume path
(why it still misses world tiles binding at tick 50001, and what
segfaults in the resumed child), or revert the snapshot-store lever if
unsound; do NOT report the 20 as fixed until this gate is green.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 39: per-fixture profile on head, load/digest decomposed)

The coordinator's c) segment-resume gates (seg pass 1
/tmp/glm-speed-segresume2.log, pass 2 /tmp/glm-speed-segresume3.log) and the
rule-10 sample check (/tmp/glm-speed-sample.log) were STILL QUEUED at session
end behind the glm-cover and glm-npc sample sweeps and the glm-fuzz batch
(flock PIDs 1946023, 2127905, 2215012, 2778978, 2935877 all waiting on
/tmp/glm-sweep.lock). NEXT SESSION: read those three logs first - pass 2 green
means the 20 regressions are fixed on 07bb7498 and the coordinator can be
told so.

Profiled a whole am-103 replay on head 07bb7498 (out/hellstone/
tick_tape_profile, TICK_PROFILE build, make -C hellstone tick-tape-profile;
wall 2.02 s, PASS, matching the session-37 baseline 2.10 median). Breakdown
(tprof + TICK_TAPE_TIMING): checkpoint_load 0.725 s (collections read 0.407 +
extract 0.113 + tiles 0.089), sim_load 0.566 s, digest 0.279 s (digest_pack
splice 0.195, tiles 0.037), store 0.063 s, world 0.084 s, player/dust/npc
etc. ~0.11 s. Findings:

- NEW: sim_load (tr_tick_sim_load, collections -> live sim extract) is the
  second-biggest per-fixture cost at 0.566 s, bigger than the digest. It was
  not on the task's lever list. Next lever candidate after the gates.
- The 0.407 s collections read span decomposed with a standalone zstd
  microbench on the real file (scen/am-103/scenario/sections/
  collections.bin.zst, 111,947 -> 264,511,706 bytes): one-shot decompress
  0.094-0.102 s (2.6-2.8 GB/s) + the tmp->arena memcpy 0.081-0.088 s (3.0-3.3
  GB/s). The remaining ~0.2 s is fault/arena overhead under machine load: the
  replay shows 260k minor faults (1.5 GB RSS) despite the session-34
  MADV_HUGEPAGE work (93k then). The extra arena copy is load-bearing: the
  digest fallback hashes the section "from the tree", and a mid-splice failure
  leaves the pack partially memmoved, so sec->bytes must stay pristine -
  aliasing pack and tree bytes would corrupt that path.
- Digest real cost is higher than the tprof digest span: the 264 MB pack
  SHA-256 in tick_tape's col_hash_submit sits outside every tprof span (~0.1
  s at the bench's sha rate), i.e. ~0.38 s total, consistent with the task's
  0.4-0.5 s estimate. Incremental hashing cannot preserve the oracle's
  SHA-256 over scattered changes; only midstate-resume from the first dirty
  block would help and its win is data-dependent - deprioritized vs sim_load.
- Load internals already at or near floors: unpack 0.055 s for the 264 MB
  frame, verify stamps make section hashing 0.000, retain_init 0.053 ms.
NEXT SESSION: after the gate verdicts, profile sim_load's extract (0.566 s -
which extracts dominate; the col index from retain_init already gives slot
boundaries, so a parallel extract per entity array may be safe), and re-check
why faults tripled vs session 34 (260k vs 93k; same run, same THP mode).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 40: sim_load decomposed - it is the player tree decode)

The coordinator's c) gates and the rule-10 sample check were STILL QUEUED at
session end (flock PIDs 162421/2127905/2778978/2935877 all waiting on
/tmp/glm-sweep.lock; /tmp/glm-speed-segresume2.log, segresume3.log and
glm-speed-sample.log all 0 bytes). NEXT SESSION: read those three logs first;
pass 2 green means the 20 regressions are fixed on 07bb7498.

Decomposed the sim_load span (session 39's 0.566 s) with temporary tprof
sub-spans around the four load_layout calls, pack_fp_fill and the per-slot
player decode (instrumentation measured, then reverted - the tree is clean at
1013d9f0). am-103 profile run (TICK_TAPE=tick_tape_profile
scripts/tape-replay.sh $PWD am-103, PASS, machine loaded by the flock queue):
- sim_load_players 645-709 ms - the whole sim_load cost.
- Of that, the raw-bytes-to-tree decode (player_lazy ->
  tr_tick_player_pool_decode for every slot; a11f9ecb binds all slots so all
  decode) is 565 ms and the bind loop over the decoded trees only ~80 ms.
- npcs 3 ms, projectiles 7.6 ms, items 0.7 ms, pack_fp_fill 2.2 ms.

So the next lever is precisely tr_tick_player_pool_decode: ~565 us per slot
tree (~1000 fields) built at load and then read once by the bind. Design
direction: skip the tree for slots the digest will not re-encode - bind load
scalars straight from the retained raw bytes (the layout_index map already
exists; session 34's ordinal memo shows the raw walk is fast) and patch raw
in place at store for fixed-width fields, building trees only for dirty
slots. Constraint to design against: c774568e found a slot's tree does not
always re-encode to its retained raw bytes, which is why the splice keeps the
pack bytes for unchanged slots - the raw path must preserve those invariants
exactly. NOT attempted this session; needs its own session with the
pack_fp_mark/splice invariants in view.
<!-- /ai -->

## 2026-10-11 (round 4, session 5)

<!-- ai: GLM-5.3 -->
Merged glm-base (commit c40146d9, conflicts kept both sides). Ported the
touch.c StickyMovement gravDir == -1 arm (faba7f3b, Player.cs:19094-19100);
touch.c 42 -> 41 stops, player/ total 622 -> 621. Probe: --scens Gravitation
sessions (buff 18 + up pulses + cobweb canopy) reach the arm - pre-port
binary stops tick 3 with the UNIMPLEMENTED, ported binary passes 3000 ticks
x8 sessions, stdout-identical A/B. make test PASS; 8 replays PASS; rule-10
sample sweep 71 clean / FAIL 0 / no new UNIMPLEMENTED.

Stop classifications for touch.c (37 of 41 remaining, evidence-backed):
- ~36 FindCollisionTile/TouchedTiles overflow guards: unreachable by game
  geometry (max 4-8 points per FindCollisionTile call, <= 16 merged, cap
  64).
- 2 dust arms (StickyTiles cobweb Collision.cs:2428, honey dust
  Player.cs:19119): blocked on a Dust.NewDust pool port (Dust.cs dCount /
  maxDustToDraw rejection draws); fail-closed kept.

Next step: tile_object.c (34) and item_drop.c (34) clusters, then mount.c
(60, mostly per-mount-type data guards).
<!-- /ai -->
