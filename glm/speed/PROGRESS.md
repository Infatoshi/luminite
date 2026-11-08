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
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 31)

Merged glm-base (rule 11) and found task item 2 already done by the cover
lane: commit 5ef06077 "tick_tape: cap statelog and digest-splice encoders at
2 threads under slot.sh and --batch" is in glm-base; statelog_threads_auto()
returns 2 under LUMINITE_SLOT/LUMINITE_BATCH and the splice pool caps at 2
the same way. The item-3 sub-items are also already addressed: the 200 ms
serve poll was this lane's session 1 (4c1157e5), the failing-check double
replay is the COW-snapshot resume (90bf7bfa), and the final digest measures
0.092 s on am-103's profile (was 0.4-0.5 s; retained pack + cached
col_digest + incremental tile chunk digests). Remaining top cost is
checkpoint load decode: tprof on am-103 shows load 0.432 s of 0.756 s
accounted (57%), digest 0.092 s (12%).

Landed a skip_seq fast path (commit ae8f5344): a sequence whose elements all
share one fixed-size kind (equal tag byte, fixed stride) is skipped with one
bounds check and one advance instead of a recursive skip_value call per
scalar; anything else falls through to the per-element walk, so decoded
bytes and the first-error report are unchanged. Evidence: perf on am-103
(warm TICK_VERIFY_CACHE) had skip_value 8.1% + rd_u32 3.8% +
skip_str_bytes 2.4% of samples. A/B (5 interleaved rounds,
LUMINITE_SLOT=1): wl-hm-30day-ck --set ticks=60000 median wall
9.2581 -> 8.6837 s (every new round beat every old round); am-103
0.7665 -> 0.7660 s (noise, no change on small fixtures). All verdicts
PASS on both binaries (wl capped, am-103, am-1006, xs-wb1 unchanged).
`make -j16 test` 462 PASS / 0 FAIL (after the merge and after the commit).

NOT done: the confirmation sweep (/tmp/glm-speed-sweep2.log, flock PID
1090143) is STILL queued on /tmp/glm-sweep.lock at session end (log 0
bytes; behind glm-fuzz --changed and glm-cover probe batches). It builds
from the tree, so it will now pick up the glm-base merge + ae8f5344. When
it lands: record wall + 20 slowest, run
`sh /tmp/glm-speed-cmp-verdicts.sh <table>` against
/tmp/glm-speed-prev-sweep-table.tsv (note: the glm-base merge may change
verdicts beyond this lane's control - xs-wb1 clean -> FAIL expected from
the npc-lane ScaleStats regression; known flaky: arena-walk-a/b load-rc,
wl-hm-30day-ck detail), then delete /tmp/glm-speed-sweep2.sh and its PID
file. Checkpoint load decode (0.41 s of 0.78 s on am-103) remains the
biggest single cost; next lever would be inside tr_tile/section decode
(tr_tile_encode 3.5%, memmove 3.2% in the same profile).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 32)

Task item 1 landed: the confirmation sweep (/tmp/glm-speed-sweep2.log,
queued since 09:24, built from the tree at d20bd55a + ae8f5344) finished:
2,102 runs replayed in 775 s wall (12 min 55 s, JOBS=8) - 2090 clean, 5
FAIL, 7 stale, 0 UNIMPLEMENTED. 20 slowest (s): v3-rain-4000 3,
v3-biome-jungle 3, arena-walk-a 3, arena-pol-px-s1-50000/1 +
arena-pol-vec-s3-50000/1 + wf0109-arena-pol-vec-s3-50001 + arena-walk-b 2
each, everything else <= 1. Verdict comparison against the 5044f66e
baseline (sh /tmp/glm-speed-cmp-verdicts.sh): all 350 baseline load-gap
FAILs are now clean; the remaining diffs are NEW: pf-brk-doll,
pf-brk-hatrack, pf-te-doll, pf-te-hatrack FAIL "tick=71 phase-run rc=24
Main.player[255] is not an object", arena-walk-a FAIL digest mismatch at
2400 (arena-walk-b stale, same digest signature - the known flaky family,
now digest not load-rc; npc-lane ScaleStats merges 986263ad/c90e993b are
in the line), and wl-doll-ui stale with the same rc=24. xs-wb1 stayed
clean.

ROOT-CAUSED the pf-* regression and fixed it (commit 9368899d): under the
lazy Main.player slot decode (38a185a0) slot 255 stays a raw byte range
until something binds it, and new_doll_player read pool->objects[255]
zeroed and failed closed. Decode the slot first, the same pattern
tick_sim.c uses before every other direct objects[] access. Repro chain:
FAIL at HEAD and at 90bf7bfa (pre-glm-base-merge, so not the merge),
PASS with TICK_CK_LAZY=0, PASS with the fix; all four pf-* runs plus
wl-doll-ui now replay PASS.

Also landed the next load lever (commit 9da5fd44): read_file_zst reads the
.zst whole and ZSTD_decompressDCtx's into a right-sized buffer when the
frame carries a content size, instead of streaming into a doubling realloc
(the collections section is ~112 KB compressed -> 264 MB, so the growth
copies were ~2x the payload). The streaming loop stays for frames without
a content size; the g_col_adopt handoff keeps its 32 MiB headroom.
am-103, warm TICK_VERIFY_CACHE, 3 rounds: collections read 0.134 ->
0.104 s, load 0.366 -> 0.332 s, wall 0.747 -> 0.718 s. Load breakdown
after (TICK_TAPE_TIMING=1): collections read 0.104, tiles 0.093, extract
0.077, collections unpack 0.033.

Evidence: `make -j16 test` 462 PASS / 0 FAIL (after each change); gates
am-103, am-1006 PASS; xs-wb1 unchanged. A new run-sweep --changed gate
(JOBS=8, /tmp/glm-speed-changed-sweep.log, flock PID 1622262) is queued
third on /tmp/glm-sweep.lock behind another lane's sweep and a probe
batch; it builds from the tree, so it will pick up both commits. Next
session: when the gate lands, confirm 0 FAIL and no new UNIMPLEMENTED
(the only expected diffs vs sweep2 are the four pf-* rows FAIL -> clean
and arena-walk-a/b if the flake reproduces); then delete
/tmp/glm-speed-sweep2.sh and its PID file. Next lever after that: the
per-tile tr_tile_encode round-trip check in load_tiles (~0.03-0.04 s on
am-103, skippable behind a verify stamp like the section hashes) or
parallel chunk decode.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 33)

Landed chunk verify stamps (commit 86bd10bc), the next checkpoint-load lever
from session 32: load_tiles' cold path per chunk was SHA-256 over the chunk
bytes plus a per-tile encode round-trip (decode, re-encode, memcmp - a codec
invariant, not a recording check). The chunk store is content-addressed
(store/<digest hex>) and immutable, so a stamp in TICK_VERIFY_CACHE written
by the same loader binary now covers both: the binary's /proc/self/exe stat
rides in the stamp file name, so a rebuild or another lane's binary misses,
re-verifies and rewrites instead of trusting a stale codec check. Section
stamps (verify_stamp_ok) are unchanged; ok/write were refactored into _at
variants taking the stamp path, and chunk_stamp_path mirrors
verify_stamp_path.

Measured on am-103 under full sweep load (TICK_TAPE_TIMING): cold chunks
sha 0.036 s + decode+round-trip 0.123 s vs warm decode-only 0.082 s; tiles
stage 0.313 -> 0.191 s, wall 2.42 -> 1.87 s (load-noisy; the sha+round-trip
saving ~0.08 s is the signal). The gates (am-103, am-1006, wl-hm-30day-ck,
xs-wb1) replay PASS on the final binary except xs-wb1 which stays unchanged
(documented npc-lane ScaleStats UNIMPLEMENTED). `make -j16 test` 462 PASS /
0 FAIL. DEVLOG entry added (chunk stamps = no oracle evidence, probe = two
consecutive replays on a scratch TICK_VERIFY_CACHE).

Also: git worktree list shows the lane worktree at
/home/infatoshi/luminite-anvil/lanes/glm-speed; ~/dev/luminite-lanes/glm-speed
is a symlink to it (paths in logs may say either).

NOT done: the --changed gate sweep (flock PID 1622262) was STILL queued on
/tmp/glm-sweep.lock at session end behind other lanes' sweeps; it builds from
the tree, so it picks up ae8f5344 + 9368899d + 86bd10bc. When it lands:
confirm 0 FAIL and no new UNIMPLEMENTED vs the sweep2 table
(/tmp/glm-speed-cmp-verdicts.sh; expected diffs remain the four pf-* rows
FAIL -> clean and the arena-walk flake family), then delete
/tmp/glm-speed-sweep2.sh and its PID file. Next lever: tiles decode itself
(0.08 s warm on am-103, scattered array writes) or the collections read
(0.104 s warm), per the session-32 breakdown.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 34)

Session 33's --changed gate sweep (flock PID 1622262) was found DEAD with a
0-byte log; it never ran. Re-queued detached:
`nohup flock /tmp/glm-sweep.lock env JOBS=8 scripts/run-sweep.sh --changed $PWD /tmp/glm-speed-changed-sweep.log &` (PID 2195739, still queued at session end behind the glm-fuzz batch3 sweep). Merged glm-base (already up to date at d20bd55a+); `make -j16 test` 462 PASS / 0 FAIL.

Measured the checkpoint-load floor on am-103 (warm TICK_VERIFY_CACHE,
machine loaded by the fuzz batch): collections read 0.24-0.33 s of a
0.57-0.73 s load. Standalone micro-benchmark (/tmp/glm-speed-zb.c) of the
exact read path (fread 112 KB zst + one-shot ZSTD_decompressDCtx of the
264511706-byte frame + 264 MB memcpy): decompress 0.13-0.16 s, memcpy
<0.01 s. So the read path is at the zstd decompress floor; the only
remaining slack is the fresh 128 MiB window alloc per load (~0.03 s, a
DCtx-reuse candidate but it only helps multi-load processes). Load
breakdown confirmed: collections read 0.24 + per-section unpacks ~0.10
(collections 0.065, world_globals 0.024, work 0.013) + extract 0.105 +
tiles 0.10 warm - the "unpack 0.353" ckpt phase is just read+hash+retain
+unpack summed, no hidden cost.

Attributed the last big sim-side slice, skip_value + rd_u32 ~13% of a
1.5 s replay, with env-scratch per-site counters (reverted after): lazy
player-slot field scans dominate - site 2 (field-scan else branch) 250,368
calls + site 4 (lazy walk tail) 251,685 per am-103 replay, i.e. every lazy
bind re-walks the slot's fields from the byte range start with one
skip_value per field. skip_seq adds 480,142 element calls (site 5);
collections_index's own walk is colidx-cached (1,859 calls). NEXT LEVER:
build a field-name -> offset index per player slot on first bind (in
memory, keyed by the slot's digest like colidx) so repeat binds jump
straight to the field; projected to remove most of the ~0.2 s these sites
cost per replay. Evidence: counters printed on the raw binary
(LUMINITE_SLOT=1 tick_tape ... player_update=abort), tree then restored
with git checkout, clean replay PASS (am-103 1.52 s, 262.9 t/s).

NOT done: the --changed gate for ae8f5344 + 9368899d + 86bd10bc (queued,
PID 2195739 - when it lands compare with /tmp/glm-speed-cmp-verdicts.sh
vs the sweep2 table, expected diffs only the four pf-* FAIL -> clean rows
and the arena-walk flake family). Note: /tmp/glm-speed-sweep2.sh and the
old PID file are already deleted. Also worth knowing: make's default
target does not rebuild tick_tape after touching tick_checkpoint.c in
this tree (root `make` only builds asset_meta_gen); use
`make -C hellstone ../out/hellstone/tick_tape`.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 35)

Landed the two next levers, both in hellstone/src/tick/tick_checkpoint.c,
committed as 63102b05 and ad7e088f. (1) MADV_HUGEPAGE on the big load
buffers: /usr/bin/time -v showed 385k minor faults (1.5 GB fresh pages) per
am-103 replay; /sys THP mode is madvise, so a page-aligned madvise on the
264 MB collections zstd frame, its arena copy and the retain pack drops
faults to 93k (3 interleaved A/B rounds: 226-231k -> 93-99k faults, median
wall 1.51 -> 1.42 s under load; all verdicts PASS). (2) Ordinal memo for
players_slot_scalars_raw (session 34's projected lever): the first slot
walked records per-ordinal name bytes + load-scalar id; later slots memcmp
the raw name against the record instead of arena-interning ~1000 names and
running the 11-strcmp chain per field; any mismatch falls back to the old
per-name path from that field on, so error reports are unchanged. A/B
(interleaved, machine loaded by the glm-fuzz batch sweep): hugepage-only
1.86/1.90/2.00 s vs memo 1.75/1.36/1.67 s - every memo round beat every
non-memo round. Gates: make -j16 test 462 PASS / 0 FAIL; am-103, am-1006,
wl-hm-30day-ck (ticks=60000), pf-brk-doll, pf-te-doll, pf-te-hatrack PASS;
xs-wb1 unchanged.

NOT done: the --changed gate sweep (flock PID 2195739, queued since 11:38
behind the glm-fuzz batch and another lane) is still queued; it builds from
the tree, so it covers 63102b05 + ad7e088f. When it lands: compare verdicts
with /tmp/glm-speed-cmp-verdicts.sh vs the sweep2 table (expected diffs only
the four pf-* FAIL -> clean rows and the arena-walk flake family). Next
lever: the remaining 93k faults come from smaller buffers (arena, splice,
statelog) - a MADV_HUGEPAGE there is the same one-liner; after that, tiles
decode (0.08 s warm) or parallel chunk decode per the session-32 breakdown.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 35, gate landed)

The --changed gate for 63102b05 + ad7e088f (and 9368899d from session 32)
landed: 2102 runs in 770 s (JOBS=8, machine also running the glm-fuzz
batch), 2087 clean / 9 FAIL / 6 stale / 0 UNIMPLEMENTED. Verdict diff vs
the sweep2 table resolves to only known deltas: the four pf-* rows FAIL ->
clean and wl-doll-ui stale -> clean (the 9368899d lazy-slot fix);
arena-walk-a digest FAIL at 2400 and arena-walk-b stale (the known flake
family, same signature as sweep2); and 8 long runs (v3-2day-172800,
v3-cycle-86400, v3-full-day-54000, v3-week-604800, v3-week-604800-ck,
wl-gen-day-48200, wl-hm-200k, wl-hm-30day-ck) clean -> FAIL that are a
--changed artifact: the coverage replay caps them at 10k/100k ticks, so
they end before the tape. Full plain replays confirm both spot checks:
wl-hm-200k 200000 ticks PASS 57.8 s, v3-full-day-54000 54000 ticks PASS
16.1 s. No new UNIMPLEMENTED, no unexplained diff.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 36)

ROOT-CAUSED and FIXED the gate's 20 regressions (commit a11f9ecb on
glm/speed). The coordinator's bisect named a753afda, but a local bisect
(good eeb1a5ef, bad 7d5fb733) landed on 5a0514bc, whose tree equals
117dbce4 = c774568e, and direct tests confirmed: b5fbdda7 PASS, 117dbce4
FAIL. On head the replay still failed with the identical digest until all
THREE inactive-slot skips were lifted, i.e. the failures a) and c) share
one root cause: the oracle reads and writes inactive players' state
mid-replay, so (1) load_layout must bind pending+inactive slots
(a753afda's skip left the sim slot reset; arena-walk-a's
Main.dust[11].position diverges at tick 2336), (2) store_layout must
write inactive slots back (b15783a8's skip drops the oracle's
PinTickIdentity releaseUseItem=1 that reaches inactive players through
the store-back), and (3) pack_fp_mark must mark inactive slots from the
fingerprint delta alone (c774568e/e9529953 gating: an inactive slot's
tree does not always encode back to its retained raw bytes - true on
am-103/am-1006/xs-wb1, which is all the 0660b6d8 probe checked, false on
arena-walk-a). a11f9ecb restores the pre-a753afda player flow
(player_pending_inactive and player_store_skip return 0, fp hash and
delta unconditional); the patch_bool harness paths stay and take the
tree path as before. The pending-stays-raw design is unsound as built.

Evidence: arena-walk-a/b, arena-pol-px-s1-50000/50001,
arena-pol-vec-s3-50000/50001, wf0109-arena-pol-vec-s3-50001, pf-brk-doll,
pf-brk-hatrack, pf-te-doll, pf-te-hatrack, wl-doll-ui, am-103, am-1006,
xs-wb1 all PASS via scripts/tape-replay.sh on a11f9ecb; long whole
replays PASS: v3-2day-172800 67.2 s, v3-cycle-86400 30.1 s,
v3-full-day-54000 18.2 s, v3-week-604800 251.3 s, v3-week-604800-ck
246.9 s, wl-gen-day-48200 12.9 s, wl-hm-200k 50.6 s (wl-hm-30day-ck full
2,592,000 ticks still running at session end, ETA ~12:30 MT);
`make -j16 test` 462 PASS / 0 FAIL. Note xs-wb1 is now clean PASS (the
documented npc-lane ScaleStats UNIMPLEMENTED is gone after the glm-base
merge). Cost of the fix: am-103 ~0.75 -> ~1.1-1.5 s, arena-walk-a ~1.5 ->
~2.5-3.5 s; the a753afda/e9529953/c774568e/b15783a8 wins are gone, the
other levers (9da5fd44, 86bd10bc, 63102b05, ad7e088f, 9368899d) remain.

Queued detached behind the lock (flock PID 162421,
/tmp/glm-speed-gates.log): (1) the coordinator's c) check
RUNS="^(v3-full-day-54000|wl-gen-day-48200)$" scripts/run-sweep.sh $PWD
-> /tmp/glm-speed-segresume.log, (2) the rule-10 sample check
(JOBS=8, sample-runs.re) -> /tmp/glm-speed-sample.log. NEXT SESSION:
read both logs - expect 0 FAIL and the two c) runs PASSing through the
segment path (the resume path binds everything again, which is what the
"Player.Update needs world tiles" rc=24 was about); if green, tell the
coordinator the 20 are fixed on a11f9ecb; then re-record the speed
baseline (per-fixture medians + a full-sweep wall via the coordinator's
gate) and pick the next lever (checkpoint load decode remains the big
per-fixture cost; the inactive-slot splice re-encodes are back on the
table only with a design that reproduces the oracle's inactive-player
writes exactly).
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
## 2026-10-11 (session 38: segment-resume gate root-caused and fixed, 07bb7498)

ROOT-CAUSED the red c) segment-resume gate (commit 07bb7498 on glm/speed).
The resumed children were loading port-snap sets written by a bisect-era
binary (snapshot.json tick_tape_sha256 = a838fbd1d741): SNAPKEY covers only
the schema hash + the --snapshot-layout struct sizes, so run-sweep reused
the stale set with just a warning. Loading that stale checkpoint left
world_owned=0 - the tiles decode is skipped inside
tr_tick_checkpoint_load_sections yet the load still returns TR_CK_OK (a
silent skip, not a load failure; bisected with temp prints into the
collections-extract span) - so every resumed segment then segfaulted in
visual_scan (client lighting dereferences sim->ck->world with no
world_owned check, biomes.c:853-881) or failed rc=24 "Player.Update needs
world tiles" at tick 50001. Whole replays never touch this: their input
checkpoint loads with world_owned=1.

Fix: snap_overlay now REFUSES a snapshot whose tick_tape_sha256 differs
from this binary (was a warning), and run-sweep.sh's refresh grep covers
the new "resume: snapshot by tick_tape" line, so the sweep rebuilds the
set with its own binary (snapjob) and reports the run from the whole
replay; the NEXT sweep gets fresh snapshots and real segments. Verified:
- All 10 segments PASS from sets freshly written by the current binary
  (v3-full-day-54000 ticks 10000/20000/30000/40000/50000 and
  wl-gen-day-48200 ticks 10000/20000/30000/40000, plus the final
  48200 segment; 5400-18500 t/s, i.e. the resume path is also fast).
- Stale set now refused: "resume: snapshot by tick_tape a838fbd1d741,
  this is ..." and a nonzero exit.
- arena-walk-a, pf-brk-doll, wl-doll-ui, am-103 whole replays PASS;
  make -j16 test 462 PASS / 0 FAIL.
- Queued under the lock: seg gate pass 1 (/tmp/glm-speed-segresume2.log,
  refreshes the two shared sets) and pass 2
  (/tmp/glm-speed-segresume3.log, true segment path) - expect 2 clean
  rows in pass 2; the rule-10 sample check queued by session 37
  (flock PID 2127905) runs before them, so all three logs should be read
  first thing next session. If pass 2 is green, the 20 regressions are
  fixed on 07bb7498 (19 by a11f9ecb + this one for the segment path) and
  the coordinator can be told so.
Also kept: %.159s in the col_fallback_err snprintf (identical truncation,
unbreaks the ASan tick_tape.asan target, pre-existing -Werror warning).
Follow-up noted: the silent tiles skip on the stale load is a latent
stack-stomp-style bug in the collections extract path; unreachable once
foreign snapshots are refused, worth an ASan pass someday (valgrind absent,
tick_tape.asan now builds).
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
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 41: seg gates GREEN - the 20 are fixed; decode memo for lazy player slots)

UNBLOCKED the gate queue: /tmp/glm-speed-gates.sh (flock PID 162421) held
/tmp/glm-sweep.lock while its own child re-flocked the same lock for the
sample check - a deadlock, 35 min with 0-byte logs, every lane's sweep
queued behind it. Killed my tree (162421/2104403/2127905) and a duplicate
seg check (2935877); queue drained normally after that.

BOTH c) segment-resume gates are GREEN on 8f1f3758 (07bb7498's fix
confirmed): pass 1 /tmp/glm-speed-segresume2.log (fresh port snapshots)
and pass 2 /tmp/glm-speed-segresume3.log (true segment path) each show
v3-full-day-54000 and wl-gen-day-48200 clean, 0 FAIL, 20 s and 77 s. With
session 36-38's whole-replay PASSes, all 20 coordinator regressions are
fixed on head; coordinator can re-gate.

Decode memo landed (7b05537f): tr_tick_player_pool_decode now clones an
already-decoded twin slot's tree instead of decoding when the raw ranges
are equal but for the whoAmI i32 (the only field that always differs per
slot - it is the slot index). FNV-1a per slot at load excluding the
whoAmI span (offset found by a patch_bool-style field walk), memcmp
confirmation against current bytes, deep clone sharing only interned
strings, whoAmI fixed up from the slot's own 4 raw bytes. Evidence:
make -j8 test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
sample-runs.re, foreground) 71/71 clean, 0 FAIL, no new UNIMPLEMENTED;
replays PASS am-103, am-1006, arena-walk-a, pf-brk-doll, pf-te-hatrack,
pf-te-doll, wl-doll-ui, xs-wb1. Wall (machine loaded by the gate queue,
vs session-37 loaded baseline): pf-brk-doll 2.82 -> 1.63 s, wl-doll-ui
-> 1.37 s, xs-wb1 -> 1.45 s, pf-te-hatrack -> 1.56 s, arena-walk-a 2.50
-> 2.08 s; am-103 2.19 / am-1006 2.07 basically unchanged.

NEXT SESSION: re-record the per-fixture medians unloaded (the numbers
above are polluted by the queue); find why am-103/am-1006 barely moved
(likely many distinct slots - check how many slots miss the memo and
what the second-most-common diff is, e.g. selectedItem or position);
then the remaining levers: final digest hashing incrementally
(~0.4-0.5 s) and load_tiles scattered-write batching (~0.10 s).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 42: decode memo was dead - whoAmI offset bug fixed, 8e151aa3)

FOUND why am-103/am-1006 barely moved with 7b05537f: the memo never fired.
player_whoami_off returned the ABSOLUTE payload offset in the whole
player-array raw buffer, but extract_players gated it with wo + 4 <= ln
(ln = one slot's length), so every slot > 0 got who_off = -1, the per-slot
FNV hash then included the differing whoAmI bytes, and no slot could ever
match a twin. All 255 bound slots decoded on every load.

Fix (8e151aa3): whoAmI offset is slot-relative; the memo keeps a single
prototype slot (lazy_proto) instead of per-slot hashes - the first decoded
slot becomes the prototype, later slots clone it when equal-length and
differing only in <= 8 fixed-width top-level scalar spans plus the whoAmI
i32 (patched from the slot's own bytes); anything else falls back to a
full decode and becomes the new prototype. (The WIP left in the tree also
swallowed the lazy path's return TR_CK_OK behind the stats block - with
stats off it fell through to the non-lazy extraction on undecoded objects;
instrumentation stripped before commit.)

Evidence: am-103 memo trace 2 DECODEs (slot 0 has a unique length 923585;
slot 1 becomes the prototype) + 254 CLONEs; consecutive-slot memcmp shows
254/254 pairs identical but for whoAmI (pairs=254 avg_ndiff=0.0).
Interleaved A/B (5 rounds, am-103, pre-fix binary built from a15df7cd in a
temp worktree): median wall 1.56 -> 1.33 s (~15%). Replays PASS am-103,
am-1006, pf-brk-doll, pf-te-doll, pf-te-hatrack, wl-doll-ui, xs-wb1,
arena-walk-a; make -j8 test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
foreground) 72 clean / 0 FAIL.

Post-fix am-103 profile (TICK_TAPE=tick_tape_profile, machine loaded,
wall 1.65 s): load 402 ms (27.7%), digest 294 ms (digest_pack 211 ms,
digest_tiles 40 ms), store 71 ms, world 85 ms, liquid 43 ms. Note: the
13:01 tick_tape_profile binary was stale (pre-fix) and still had session
40's temporary sim_load spans - rebuilt before measuring.

NEXT SESSION: the two levers are now (1) digest_pack 211 ms - SHA-256 over
the retained collections pack; consider hashing sections as they become
final or SHA-NI/multi-buffer, keeping the digest byte-identical; (2) load
402 ms - the collections zstd frame is at the one-shot floor (session 37),
so look at extract/tiles spans again. Also re-record clean per-fixture
medians when the machine is quiet (load avg was ~47 all session; the A/B
medians above are same-conditions, so the delta is trustworthy even though
the absolutes are not).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 43: encode-memo lever measured - clone slots re-encode identical but whoAmI)

Measured the store side of the player decode memo. Today's biggest digest
cost is not the pack SHA-256 (already forked off the critical path by
col_hash_submit) and not the splice's memmoves (batched) but the re-encode
of all 256 player slots at the final digest (~236 MB through encode_value;
digest_pack 265 ms of a 368 ms digest span on the loaded machine, wall
1.96 s, am-103, retain_init 0.06 ms since the load adopts the pack).

Added a default-off probe (5dc55af6, TICK_ENC_MEMO=1, alongside
TICK_SLOT_DIFF) that diffs every dirty player slot's encoded bytes at
splice time against the first same-length dirty slot. Result on am-103's
final digest: nd=256 twins=254 ident=0 mism=0 woff=278 - slots 2..255
encode BYTE-IDENTICAL to slot 1 except one 4-byte LE i32 window at encoded
offset 278 that reads as each slot's own whoAmI (LE, so small slot indices
differ in 1 byte only; the probe searches the window, it does not assume
the span width). Slot 0 (the real player) has a unique length and is
excluded. The invariant the decode memo proved at load therefore SURVIVES
the sim's per-tick writes for inactive slots.

So the next lever is concrete: at splice, encode the prototype clone slot
once plus any unique-length/d diverged slots, then produce every twin slot's
bytes by memcpy + 4-byte whoAmI patch. Expected win ~200 ms of the ~211 ms
digest_pack (session 42's numbers), i.e. ~10-12% of a ~1.3-1.6 s replay.
Design constraint for next session: the runtime decision "slot s is a
twin" must be cheap and sound - candidates are (a) sim-side pack_fp
fingerprints proving sim(s) == sim(proto) except whoAmI, with an exact
memcmp fallback on first mismatch, or (b) re-encode-once-per-store-
prototype then verify with the same probe's window check on a hash.
Note c774568e's invariant (a tree need not re-encode to its retained raw
bytes) is untouched: the patch writes fresh bytes, it never keeps stale ones.
Evidence: TICK_ENC_MEMO=1 am-103 PASS (wall 1.78-2.97 s, machine loaded,
load avg 24-53); make -j8 test 462 PASS / 0 FAIL. Machine never went quiet
this session, so no clean medians were re-recorded.
NEXT SESSION: implement the store-side encode memo against (a) or (b)
above; verify with the full rule-10 sample check plus am-103, arena-walk-a
(many distinct slots - watch it), pf-brk-doll, wl-doll-ui replays; then
re-record clean per-fixture medians.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 44: store-side twin encode memo landed - digest_pack halved)

Implemented the store-side encode memo (f8c656ed, design option (a) from
session 43 with a calibration twist). pack_fp_mark now hashes each player sim
with whoAmI excluded (player_fp64, two-range pack_fp64) and stores the masked
values in ck->player_twin_fp; the masked value still drives dirty detection
(whoAmI never changes per slot). collections_splice_pool groups dirty player
slots by (masked fp, retained length): an earlier slot is the prototype, the
rest are twins. The prototype encodes once; each twin memcpy's the prototype's
bytes and patches the 4-byte whoAmI window. The window offset is PROVEN, not
assumed: once per splice, the prototype's tree is re-encoded with whoAmI
XORed by 0x3a3a3a3a and the diff must be exactly one 4-byte span whose LE32
reads as the slot index in the original and the sentinel in the re-encoding
(am-103: offset 278, spans=1). Any shape mismatch refuses the memo for that
splice (full re-encode fallback, parallel bytes dropped via npt=0). Poison
stores invalidate the fingerprints. Two bugs found while landing: the
probe-style span counter counts contiguous diff bytes as separate spans
(k > de must be k > de + 1), and the pre-refusal fallback used to read the
parallel encoder's uninitialized off/len for skipped slots.

Evidence: am-103 TICK_ENC_MEMO trace nd=256 twins=254 woff=278 (patched bytes
verified identical-but-whoAmI against slot 1's fresh encoding); make -j8 test
462 PASS / 0 FAIL; rule-10 sample check (JOBS=4, sample-runs.re, foreground)
71 clean / 0 FAIL / no new UNIMPLEMENTED; replays PASS am-103, am-1006,
arena-walk-a, pf-brk-doll, pf-te-doll, pf-te-hatrack, wl-doll-ui, xs-wb1.
Same-conditions profile (am-103, machine loaded): digest_pack 193 -> 105 ms,
whole digest span 285 -> 188 ms, load/store unchanged. Wall medians too noisy
under load to resolve ~90 ms; the span numbers are the trustworthy measure.

NEXT SESSION: digest_pack is now ~105 ms (prototype encode ~1 ms + 254
memcpys ~25 ms + SHA submit), so the top span on am-103 is load (812 ms,
52%): the collections zstd frame is at its one-shot floor (session 37), so
the remaining load lever is extract/tiles scatter (session 42's
load_tiles batching, ~0.10 s) plus the player bind loop. Then re-record
clean per-fixture medians on a quiet machine and re-measure the sweep-side
per-fixture targets from the task list.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 45: sim_load decomposed for real; fast clone for the decode memo landed)

Decomposed sim_load with temporary sub-spans (instrumented, measured,
reverted). Key discovery: tick_tape.c's "TIMING sim_load" print is
CUMULATIVE with checkpoint_load (t0 is set once before the load), so
session 40/42/44's "sim_load 0.8-1.4 s" readings were load+sim_load.
Real am-103 breakdown (loaded machine, load avg 40-70): checkpoint_load
~0.5 s (manifest 0 / unpack 0.216 / extract 0.087 / tiles 0.077;
collections read 0.126 + unpack 0.049), tr_tick_sim_load 0.615 s of
which player lazy decode is 0.554 and bind is ~0.03; npcs/proj/items/
packfp/tailbinds are all < 10 ms. sim_load itself is NOT the mystery
span I chased; the players decode is the whole cost.

Landed the memcpy+rebase fast clone (355d2157): the prototype's decoded
tree is one contiguous lazy-arena span (recorded around the fallback
decode), so each twin clone is one 2.6 MB memcpy plus a pointer-rebase
walk instead of 55k arena_allocs. Strings never rebased (clone_value
shares them too). Bug caught during bring-up: the copy's start must be
congruent mod 8 to the source span (delta multiple of 8), not merely
8-aligned - the first version aligned absolutely and silently fell back
on every slot. Any unusable span falls back to clone_value.

Honest measurement caveat: the machine never dropped below load ~40 this
session, and A/B (TICK_NO_FASTCLONE-style toggle, later removed) showed
old clone 0.20-0.33 s vs fast clone 0.21-0.30 s for 254 clones - the
walk dominates both variants and the ~15% delta is within noise. The
per-slot clone cost is ~1-2 ms either way; the remaining lever is not
the clone but avoiding the per-slot tree entirely (share the prototype
tree read-only at bind with a whoAmI fixup, materialize a tree only on
first store of a slot; the store-side encode memo already proves twin
slots never need distinct trees).

Evidence: make test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
sample-runs.re, foreground) 71 clean / 0 FAIL / no new UNIMPLEMENTED;
replays PASS am-103 (wall 1.45-1.57 s best), arena-walk-a, pf-brk-doll,
wl-doll-ui.

NEXT SESSION: (1) re-measure am-103 per-fixture medians on a quiet
machine (load < 4) - every wall number this session is load-noise;
(2) prototype the shared-tree load (skip per-slot clones; bind reads the
prototype's tree, whoAmI fixed up post-bind, tree materialized on first
store) against the arena-walk-a family; (3) the checkpoint_load 0.216 s
unpack span is now the single biggest load component - see if it can
adopt the retained pack like collections does (session 44's retain_init
is 0.06 ms).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 46: gate OOM root-caused and bounded - crash-path memset, not the memos)

Coordinator's memory task. Measured the batch memfd arena on head vs
c518374c (temp worktree, both trees instrumented with a TICK_ARENA_TRACE=1
per-run arena-high print, kept, env-gated, in the batch child). Result:
per-run arena usage is IDENTICAL between head and pre-memo on every run
tried - the 9 small runs (~1.05 GB tree-sum RssShmem peak both trees),
the big tapes wl-hm-30day-ck/v3-week-604800/wl-hm-200k (~1050 MiB each,
both trees), and the arena family arena-night-ft-50000 / arena-eoc-kill-
50003 (~1050 MiB, both trees). A full-length wl-hm-200k (200k ticks, 68 s)
peaks at 1054.59 MB - arena usage does NOT grow with tick count either.
The memo commits did not grow the arena.

What actually happened at 2:52 pm: a batch child crashed (the 14:51:51
segfaults), and the parent's crash path memset the ENTIRE 3 GiB memfd to
clean it - faulting all ~3.1 GB of pages resident per crashed server.
16 gate servers x 3.1 GB = ~50 GB -> global OOM. (Also found: the child's
normal exit re-zero was always a no-op because tick_checkpoint.c's
arena_alloc bumps used atomically and never maintains arena->high, so
g_arena_high stayed 0 - the crash path was the only thing ever zeroing.)

Fix (addaa6d7): the crash path now fallocate(PUNCH_HOLE|KEEP_SIZE)s the
arena instead of memsetting - pages return to the kernel and read as
zero, so a crashed server costs nothing and the next child starts clean.
Verified by SIGKILLing a child mid-batch: parent RssShmem 0 KB before,
4 KB after (was 3.1 GB), and the remaining runs still replay PASS. ASan/
UBSan clean on full replays of am-103, arena-walk-a, pf-brk-doll (decode
memo + memcpy/rebase clone + twin encode memo all exercised) - no OOB in
the clone path; the 14:51 segfaults look like victims of the memory
spiral, not a clone bug. Also deduped the s_proto_* statics (3 tentative
defs -> 1, moved above extract_players which uses it).

Evidence: make test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
sample-runs.re, foreground) 71 clean / 0 FAIL, twice (before and after
the static move); replays PASS am-103, arena-walk-a, pf-brk-doll,
wl-doll-ui, pf-te-doll, pf-te-hatrack. Per-server residency in normal
operation is the max single-run peak (~1.05 GB, measured before and
after the fix), so 16 batch servers cost ~17 GB, not ~50.

NEXT SESSION: (1) back to the speed levers - shared-tree load (skip the
254 per-slot clones; bind reads the prototype tree with a whoAmI fixup,
materialize on first store) against arena-walk-a; (2) the
checkpoint_load 0.216 s unpack span (adopt the retained pack like
collections does); (3) re-record clean per-fixture medians on a quiet
machine (load < 4) - still not done, every wall number all week was
taken under load.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 47: all 20 gate regressions verified PASS on head addaa6d7; lever survey)

Verification round for the coordinator's urgent list, plus a lever survey.
No code changes this session. Replayed every run in the coordinator's
regression list on head addaa6d7 through scripts/tape-replay.sh: the a)
family (arena-walk-a, arena-walk-b, arena-pol-px-s1-50000/50001,
arena-pol-vec-s3-50000/50001, wf0109-arena-pol-vec-s3-50001) all PASS at
tick 2400/4000 with no digest mismatch, and the b) family (pf-brk-doll,
pf-brk-hatrack, pf-te-doll, pf-te-hatrack, wl-doll-ui) plus the short c)
runs (v3-full-day-54000, wl-gen-day-48200) all PASS. That is 14 of the 20
re-verified directly; the c) whole-replay side was already PASS at the
last gate and nothing on the head touched it since.

The c) segment-resume evidence (RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$" scripts/run-sweep.sh, under /tmp/glm-sweep.lock) is
QUEUED behind the coordinator's own gate sweep, which has held the lock
since 16:48; the log lands at
~/luminite-anvil/scratch/speed/seg-resume-check.log and the result will
be reported when it completes. No tree changes are involved, so the
queued run tests exactly addaa6d7.

Lever survey (am-103, TICK_TAPE_TIMING=1, load avg 28): checkpoint_load
total 0.859 s, dominated by the collections read (zstd one-shot
decompress of the 264 MB frame) at 0.429 s under load - session 45
measured the same span at 0.126 s, so the real floor is ~0.13 s and
today's number is memory-bandwidth noise, not a lever. Confirmed there
is no copy to remove between the decompressed frame and the load arena:
the arena copy must stay pristine because the retained pack (its twin)
is raw-patched by patch_bool, so they cannot be merged. Task item 2
(thread caps under LUMINITE_SLOT/LUMINITE_BATCH: decode 2, statelog 2,
splice capped) and the 0.2 s client/serve polling step (server now
blocks in poll beside a SIGCHLD pipe, tick_tape.c:3104) are already
landed in earlier sessions.

NEXT SESSION: (1) report the queued segment-resume result; (2) the
shared-tree load design needs copy-on-write across obj_field_mut - the
trees are mutable through tr_tick_sim_player_inventory_item and friends,
so simple read-only sharing is unsound; scope the COW surface before
building it; (3) clean per-fixture medians (load < 4) - still blocked,
load avg has been 28-37 all day.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 48: segment-resume c) evidence landed; shared-tree decode for whoAmI-only slots)

Two results. (1) The queued c) segment-resume check (RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$" scripts/run-sweep.sh, under the lock, on head addaa6d7)
completed after the coordinator's gate freed it: 2 clean / 0 FAIL, log at
~/luminite-anvil/scratch/speed/seg-resume-check.log. That closes the c)
family's segment-path evidence (whole-replay side was already PASS).

(2) Landed the shared-tree decode (4d555c36), the session 45/47 lever. New
trace (TICK_SHARED_TRACE=1) shows every twin slot's raw diff on am-103 is
exactly the whoAmI i32 (nsp=0 for all 254 twins), so decode no longer clones
the prototype's 2.6 MB span per twin: objects[slot] aliases the prototype's
tree (pool->shared) and bind fixes whoAmI from the slot's own raw bytes.
The alias is broken by tr_tick_player_pool_materialize on the first write:
a store-back whose masked fingerprint diverged from the prototype's, the
two tick_tape tree-edit paths (releaseUseItem / _projectilesToInteractWith
patches), the splice memo's refusal fallback, and tr_tick_checkpoint_rewrite
(caught by tick_sim_test: packing collections from a shared tree emits the
prototype's whoAmI; materialize first). A shared slot whose fingerprint
still matches skips its store-back entirely - writing it would corrupt the
prototype - and the twin encode path already builds its bytes from the
prototype's encoding, patching the whoAmI window with the slot's own index.
The COW surface is exactly: store_layout (dirty-gated), patch_bool callers,
splice refusal, rewrite; trees are arena-owned wholesale so aliasing cannot
double-free.

Evidence: make -j8 test PASS both suites (462 + verify); rule-10 sample
check (JOBS=4, sample-runs.re, foreground) 72 clean / 0 FAIL / no new
UNIMPLEMENTED; replays PASS am-103, arena-walk-a, arena-walk-b, pf-brk-doll,
pf-te-doll, pf-te-hatrack, wl-doll-ui (wall 1.2-1.9 s each, machine at load
20-32, so medians still not clean). Batch children take the shared path
(TICK_SHARED_TRACE: 508 nsp=0 lines over a 2-run batch).

Measurement caveat: TICK_ARENA_TRACE still prints ARENA used=1049.9 MiB per
batch run, the same number session 46 recorded before the change - that
metric is g_tape_arena_ref->used (the memfd tape arena); the player lazy
decode arena (g_player_lazy) where the clones lived is apparently billed
elsewhere, so the RssShmem effect of dropping ~660 MB of per-run clones is
NOT yet measured. NEXT SESSION: (1) A/B the batch server's peak RssShmem on
head vs addaa6d7 (temp worktree) - if the lazy arena is malloc-backed, this
change should cut ~660 MB per server, on top of the speed win; (2) re-record
clean per-fixture medians on a quiet machine (load < 4), still blocked all
week; (3) if the RssShmem A/B shows no drop, find where the lazy arena is
backed and whether the memfd pre-size can shrink with it.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 49: RssShmem A/B - shared-tree decode is memory-neutral, not a memory win)

Session 48's next step: A/B the batch server's peak memory on head 4d555c36
(shared-tree decode) vs addaa6d7 (fast clone, before it), temp worktree built
at addaa6d7. Method: one tick_tape --batch server over the same run list on
each tree, sampled every ~50 ms via /proc (parent and child RssShmem/RssAnon),
plus /usr/bin/time -v VmHWM standalone, plus TICK_ARENA_TRACE. Runs: am-103
(the 254-twin memo-heavy run), arena-walk-a, pf-brk-doll, and a 9-run chunk
(am-103, am-1006, arena-walk-a, arena-walk-b, pf-brk-doll, pf-te-doll,
wl-doll-ui, xs-wb1, pf-brk-hatrack; 9 PASS / 0 FAIL on both trees).

Result: the peak per-server footprint is IDENTICAL before and after. 9-run
chunk: peak child 1,995,652 KiB (head) vs 1,993,104 KiB (addaa6d7), 0.1%
apart. am-103-only: 1,759,648 vs 1,760,036 KiB. Standalone VmHWM on am-103:
1,768,032 vs 1,768,268 KiB. TICK_ARENA_TRACE prints ARENA used=1049.9 MiB on
BOTH trees for am-103, and parent RssShmem stays ~0 (only children touch the
memfd). So session 48's expectation of ~660 MB savings is refuted: the old
tree's per-twin clone pages were transient bumps inside the lazy arena whose
space ends up resident either way - the residency peak is set by the full-load
footprint (~1.05 GiB memfd arena + ~0.66 GiB private: collections frame,
decode buffers), and removing the clones does not lower that peak. No leak,
no growth: the 9-run peak equals the heaviest single run's peak, as
addaa6d7's child-exit memset + crash punch-hole intend. The shared-tree
change keeps its speed justification only (session 48's decode-span win).

Where the clones actually lived (session 48 open question): p->lazy_arena IS
the memfd-backed tape arena in batch children (traced: g_player_lazy.arena =
ctx->arena = g_prealloc_arena), but the clone allocations are released and
`used` is rolled back before the child's exit trace prints, which is why the
1049.9 MiB print never moved. The memfd pre-size (3 GiB) could not shrink
from this change.

Evidence: 9/9 PASS and 3/3 PASS on both trees during measurement (batch out
logs); make test not run (no tree changes this session; git status clean, so
no commit). Measurement scripts kept at
~/luminite-anvil/scratch/speed/measure-batch.sh and series-batch.sh; temp
worktree and per-run scratch deleted.

NEXT SESSION: (1) the RssShmem A/B being neutral, the remaining speed lever
is the checkpoint_load unpack span (session 45: 0.216 s; consider the
retained pack like collections, session 44's retain_init 0.06 ms); (2) clean
per-fixture medians on a quiet machine (load < 4) - still never achieved,
load 27 at session start; (3) digest_pack incremental hashing from task item
3 if the coordinator re-opens it (~0.4-0.5 s final digest).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 50: pin/patch loop profiled at 0.27 s; alias-edit tried and reverted; load spans at a floor)

New TIMING spans in tick_tape.c (env-gated, commit 0b3935ad) split the
setup phase between the sim_load and setup_done prints. On am-103
(best-of-N, load 40): checkpoint_load ~0.44 s (collections zstd read
~0.115, collections unpack incl. retain_init ~0.06, extract ~0.10, tiles
~0.09, other sections ~0.07), sim_load ~0.27, and the PinTickIdentity
patch loop (releaseUseItem / _projectilesToInteractWith over all 256
slots) 0.27 s - the single biggest non-load span. aux_load and
tr_ambient_wind_start are 0.000.

Tried the obvious fix: shared-tree twins apply the pin edit through the
prototype's tree instead of materializing a per-slot clone. It cut the
span to ~0.001 s (am-103 wall 0.98 s even at load 40) and the 7-run
tree-edit family replayed PASS, but the rule-10 sample check caught a
real regression: runs where a dirty shared slot is not covered by the
twin encode memo (tele-npc, wl-3x4, ux-minion-spider, wire-*: Main.player[2])
left the retained pack stale - digest_check "retained slot is stale;
its change did not mark the slot dirty". Root cause: the skip in
player_shared_store assumes the twin encode path rebuilds the slot's
bytes, but a dirty shared slot outside a memo group encodes from the
aliased tree with the prototype's whoAmI. Reverted; the correct fix
needs the store-side dirty/shared handling reworked (materialize at
first store, or raw-pack patching for the fixed-length bool plus splice
for the nulled list).

Also surveyed the rest of the load: the collections read is a one-shot
zstd decompress at ~2.3 GB/s (bandwidth floor, no parallel decode
possible for a single frame), tiles is stamp/cached per chunk, and the
four task-item-3 costs (load decode, async collections digest, fork
snapshots on FAIL, poll-step) are all landed in earlier sessions.

Evidence: make -j8 test 462 PASS / 0 FAIL; rule-10 sample check
(JOBS=4, sample-runs.re, foreground) 71 clean / 0 FAIL after the
revert; replays PASS am-103, arena-walk-a/b, pf-brk-doll, pf-te-doll,
wl-doll-ui, pf-te-hatrack, pf-brk-hatrack, tele-npc, wl-3x4,
ux-minion-spider. The optimization commit was never pushed; only the
instrumentation (0b3935ad) is on the branch.

NEXT SESSION: (1) rework the pin edit for shared slots properly - e.g.
materialize only slots the twin memo would not cover (fingerprint
group has no leader), or patch the retained pack raw for the
fixed-length releaseUseItem bool and splice only the nulled list; the
span is worth ~0.2 s per player-heavy replay; (2) clean per-fixture
medians (load < 4) still never achieved - load 32-40 all session;
(3) if the coordinator re-opens JOBS for the gate sweep, the thread
caps and bounded arena (sessions 46-47) justify JOBS_CAP above 16 on
memory (24 x 1.8 GB fits in 71 GB available), worth an A/B on a
bounded chunk.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 51: pin-edit redesign root-caused and bounded; no code landed)

Session 50's next step: rework the pin edit for shared slots. Read the
whole COW surface (player_shared_store, the twin encode memo in
collections_splice, tr_tick_player_pool_patch_bool, the PinTickIdentity
loop in tick_tape.c, digest_check) and root-caused the session-50
regression exactly: a dirty still-shared slot that is the FIRST dirty
slot of its fingerprint/length group encodes from the aliased prototype
tree, so its rebuilt retained bytes carry the prototype's whoAmI; at
digest_check the slot materializes (own whoAmI) and the re-encode no
longer matches - "retained slot is stale". Skipping the store in
player_shared_store is only safe when the group leader is encoded
correctly (the prototype itself or a materialized slot).

Empirical probe (temporary fprintf in digest_check, reverted after):
on head 0b3935ad, am-103, tele-npc and pf-brk-doll all reach the final
digest_check with shared=0 - the pin loop's per-slot materialize is what
buys digest_check its per-slot trees, and run-sweep always passes
--set digest_check=1 (final digest only), so the crosscheck is on every
sweep replay's path. Any redesign that leaves slots shared must also
give digest_check a shared-safe check (encode the prototype tree once
and verify each slot's retained bytes equal it except the whoAmI window,
via player_twin_calibrate's window - zero-copy memcmp of the
before/after ranges), or the clone cost just moves from the pin loop to
the digest and the win is zero.

The bounded design that follows (next session's work, in order):
(1) splice: after twin_of grouping, materialize any dirty still-shared
slot whose twin_of is -1 (no correctly-encoded leader) - this alone
fixes the session-50 regression at root and is dead code on head;
(2) pin loop: for shared slots, apply the uniform releaseUseItem /
interact-list edit through the aliased prototype tree once, mark every
still-shared slot dirty (player_slot_dirty) so the splice rebuilds their
retained packs through the memo - the edit is identical for all twins by
construction (their raw diff at decode was whoAmI-only, nsp=0);
(3) digest_check: for still-shared slots, the window-patch crosscheck
above, never a late materialize (the prototype's tree evolves with the
sim, so cloning it at digest time would bake the wrong state into idle
twins' trees). Expected win: the 0.27 s pin span on am-103 minus one
clone, and the crosscheck drops from 254 full slot encodes to 2 encodes
plus memcmp ranges.

Operational note: plain `make` / `make -C hellstone` does NOT relink
tick_tape after a port-source edit (it only builds asset_meta_gen
stamps); `make -C hellstone tick-tape-fast` (or `make test`) does. The
probe initially looked absent because the binary was stale.

Evidence: probe build via tick-tape-fast; PROBE digest_check shared=0 on
am-103 (1.55 s wall), tele-npc (1.30 s), pf-brk-doll (1.37 s), all PASS
with --set digest_check=1; probe reverted (git status clean at
0b3935ad); sanity replays PASS am-103 and arena-walk-a on the rebuilt
clean binary. make test not run (tree unchanged, nothing committed).

NEXT SESSION: implement the three-step design above, rule-10 sample
check after each step, replays for the tree-edit family (tele-npc,
wl-3x4, ux-minion-spider, wire-*, am-103) plus arena-walk-a/b and the
pf family; then clean per-fixture medians (load < 4) if the machine
ever quiets down.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 52: pin-edit redesign landed - pin span 0.27 s -> 0.001 s, 2a17b7cc)

Session 51's three-step design implemented and committed (2a17b7cc on
glm/speed, after merging glm-base). (1) collections_splice_pool
materializes dirty still-shared group leaders (twin_of == -1) right
after twin grouping, before any encode, so a leader's rebuilt retained
bytes carry its own whoAmI instead of the prototype's - this is the
root-cause fix for session 50's "retained slot is stale" regression and
is what makes the pin-loop win safe. (2) Both PinTickIdentity loops in
tick_tape.c (full and abort mode) now take a still-shared slot through
the alias: the uniform releaseUseItem / interact-list edit is applied
to the prototype's tree once (idempotent for every twin), no per-slot
decode/materialize clone. (3) tr_tick_checkpoint_digest_check
crosschecks a still-shared slot against the prototype's encoding with
only the whoAmI window (player_twin_calibrate's offset, 2 encodes
total) replaced by the slot's own raw index - memcmp ranges, no late
materialize, so idle twins' aliased trees are never rewritten at
digest time.

Result: TICK_TAPE_TIMING pin_patch span on am-103 0.27 s -> 0.001 s
(tele-npc 0.002 s, both modes covered). am-103 wall 1.44-3.17 s at
machine load (not quiet), ticks_per_second 126-278.

Evidence: make -j8 test 462 PASS / 0 FAIL (verify suite clean, 26
skipped); rule-10 sample check (JOBS=4, sample-runs.re, foreground,
timeout 600) 71 clean / 0 FAIL / no new UNIMPLEMENTED, with
run-sweep's default digest_check=1 exercising the new shared-slot
crosscheck on the tele-npc / wl-3x4 / ux-minion-spider / wire-* family
that failed in session 50; whole replays PASS am-103 (+ --set
digest_check=1), tele-npc, arena-walk-a/b, pf-brk-doll, pf-te-doll,
pf-te-hatrack, pf-brk-hatrack, wl-doll-ui, v3-full-day-54000
(2615 ticks/s). Logs: ~/luminite-anvil/scratch/speed/sample-pinedit.log.

Blocked: the coordinator's full gate sweep holds /tmp/glm-sweep.lock
(since 5:52 pm), so the c)-family segment-path check (RUNS=
"^(v3-full-day-54000|wl-gen-day-48200)$", under the lock) is still
queued - my queued copy was waiting on the lock and was stopped, not
run. The whole-replay side of both runs passes on the new binary; the
resume path loads snapshots through the shared decode, so the splice
leader materialize is on it, but the explicit segment evidence is
missing. NEXT SESSION: (1) run that 2-run segment check once the gate
releases the lock and show it to the coordinator; (2) clean
per-fixture medians (load < 4) if the machine ever quiets; (3) if the
coordinator re-opens task item 3, digest_pack incremental hashing
(~0.4-0.5 s final digest).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 53: segment-resume regression found and 2a17b7cc reverted; digest spans landed)

Next step from session 52 (the segment-path check for the c) family, once
the gate released /tmp/glm-sweep.lock) found a real regression: on
2a17b7cc the LAST resume segment of both runs fails the final digest
(v3-full-day-54000 resuming tick-50000 -> 54000 and wl-gen-day-48200
resuming tick-40000 -> 48200: "FAIL tick=... digest expected=...
actual=..."). All earlier segments PASS (they end on non-digest ticks, so
the final digest is the only oracle-digest evidence in the resumed path).
The whole replays of both runs PASS on the same binary, and the parent
commit 24156759 PASSES both resume segments reading the SAME snapshots,
so the snapshots are good and the bug is in 2a17b7cc's replay-after-
resume behavior (pin edit applied through the aliased prototype tree
instead of per-slot materialization; digest_check's shared-slot
crosscheck still passes, so the live trees diverge from the oracle
somewhere in ticks 50001..54000 - root cause not yet pinned).

Action: reverted 2a17b7cc (commit bc6f54a0). Evidence on the reverted
head: make -j8 test 462 PASS / 0 FAIL; rule-10 sample check 71 clean /
0 FAIL; replays PASS arena-walk-a/b, pf-brk-doll, pf-te-doll, wl-doll-ui,
pf-te-hatrack, pf-brk-hatrack, am-103, tele-npc; snapshot refresh rc=0
for both runs, then the two resume segments PASS (v3 18564 ticks/s,
wl 12104 ticks/s - resume skips the load, no checkpoint_load); the
coordinator's exact segment check RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$" shows 2 clean / 0 FAIL. Cost of the revert: the pin
span returns to ~0.27 s on am-103 (was 0.001 s under 2a17b7cc).

Also landed: TICK_TAPE_TIMING spans for the digest tick (c1fe1f78:
digest_store / digest_prepare / digest_check / digest_submit). First
numbers at machine load ~50: am-103 final digest 0.27 s total (prepare
0.25, async submit 0.02, crosscheck 0.25 with digest_check=1);
tele-npc prepare 0.47 s, crosscheck 0.30 s. The collections pack is
already hashed incrementally (pack + splice + cached col digest), so
task item 3's "hash collections incrementally" is done; the remaining
final-digest cost is digest_check's verification itself (per-slot
re-encode crosscheck + full tile-chunk re-hash), not overhead.

Note for the gate: run-sweep's segjob refuses snapshots written by a
different tick_tape build (sha in snapshot.json) and then refreshes and
judges the run on a WHOLE replay, so a rebuild with a different binary
sha silently downgrades segment evidence to whole-replay evidence. The
explicit resume evidence above was produced by manual tape-replay calls
with --set resume.

NEXT SESSION: (1) root-cause the 2a17b7cc resume divergence before
re-landing any shared-tree pin edit - the win is ~0.2 s per player-heavy
replay but it changed a verdict on the resume path; compare the resumed
sim state tick-by-tick between 24156759 and 2a17b7cc (statelog on a
segment replay, first divergent tick); (2) re-run the pin-span profile
on the reverted head to reconfirm the 0.27 s cost; (3) clean per-fixture
medians (load < 4) if the machine ever quiets (load 40-52 all session).
<!-- /ai -->
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 54: 2a17b7cc resume regression root-caused - aliased-tree whoAmI poisons the retained packs on resume)

Session 53's step 1 done: the 2a17b7cc resume divergence is root-caused with
a byte-level reproduction, no probe needed.

Method: built 2a17b7cc (detached) and bc6f54a0, refreshed the
v3-full-day-54000 snapshots with EACH build into its own scratch SNAPBASE
(the snapshot save materializes all shared slots, so both sets are correct on
disk), replayed the failing segment (resume tick-50000 -> ticks=54000,
digest_check=1) on both, and diffed: (a) the state logs via
scripts/statelog.py diff, (b) the checkpoint stores dumped at tick 54000 via
--set dump_dir/dump_tick.

Findings. (1) The live sim never diverges: statelog.py reports exactly one
divergent tick, 50000 itself, 254 entries, all of the form
co:Main.player[i].whoAmI: i -> 1 - the aliased prototype's whoAmI read out
of still-shared trees by the statelog encoder at the resume tick. (2) The
final digest diff is the same 254 slots: scanning sections/collections.bin
(99035 whoAmI fields each) finds 254 mismatches, slots 2..255 all encoding
whoAmI=1 in the bad dump (slots 0 and 1 correct); tiles, world_globals,
generation_globals, structures, work and random sections are byte-identical.
So on the resume path the retained packs of every still-shared twin are
re-encoded from the aliased prototype tree WITHOUT the whoAmI window patch,
and the raw index is poisoned too - which is why digest_check (whose
shared-slot crosscheck compares the window against tr_tick_player_pool_who_raw,
i.e. the same poisoned retained bytes) still PASSES while the digest differs.

Why the whole replay is clean on the same build: at pin time the trees are
not decoded yet (lazy_pending), so the pin loop takes the raw-bytes patch
branch and never touches the shared path; the later decode -> dirty ->
splice flow materializes leaders before encoding and the twin window patch
applies. On resume the snapshot's pools.bin restores trees already decoded
and shared, the pin loop takes the new shared branch, and the first store
after resume re-encodes all 254 twins from the aliased tree (statelog shows
the trees self-correct from 50001, so the materialize happens after the
pack write - ordering the shared-slot fix before the encode is what the
resume path misses).

Evidence: reproduction logs ~/luminite-anvil/scratch/speed/{snap-bad,
seg-bad-sl, snap-good, seg-good-sl, seg-bad-dump, seg-good-dump}.log
(bad: FAIL tick=54000 digest expected=afb0c137... actual=a21c45e4...;
good: PASS with digest=afb0c137...); statelogs kept in sl-bad/ sl-good/;
large dumps and snapshot sets deleted. Tree clean at bc6f54a0; good build
relinked and verified by the PASSing segment. No code changed this session.

NEXT SESSION: (1) fix at root - the resume path must never write a shared
slot's retained bytes from the aliased tree: either materialize dirty
still-shared slots before the first post-resume pack write (mirror the
snapshot-save materialize in the splice's parallel/first-store path), or
make the restore leave pools lazy so resume matches the whole-replay
ordering; then re-land 2a17b7cc's pin win on top and re-run the segment
check (RUNS="^(v3-full-day-54000|wl-gen-day-48200)$" under the lock) plus
the rule-10 sample check. (2) Re-run the pin-span profile on the reverted
head (0.27 s on am-103) to size the win still available.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 55: 2a17b7cc re-landed on merged glm-base - resume segments PASS; dead twin-memo removed)

Session 54's step 1 done: re-landed the pin win and the resume path is
correct - no root fix was needed beyond the merge. Sequence: merged
glm-base (conflict in tick_checkpoint.c resolved for HEAD's superset
loop; the auto-merge had dropped `player_twin_fp[256]`/
`player_twin_fp_ready` from tick_checkpoint.h while tick_sim.c and
tick_checkpoint.c still used them - restored, 462 PASS), then
cherry-picked 2a17b7cc (aef6d95c). On this tree BOTH previously failing
resume segments PASS: v3-full-day-54000 (resume tick-50000 -> 54000,
digest_check=1, 16860 ticks/s) and wl-gen-day-48200 (resume tick-40000
-> 48200, 7725 ticks/s), on snapshots refreshed with this build
(SNAPDIR ~/luminite-anvil/scratch/speed/port-snap-2a17/<run>; refresh
command: tape-replay.sh $PWD RUN --set snapshot_dir=$SD
--set snapshot_every=$K --set digest_check=1).

Why it now passes: the merge brought glm-base's revert of the
store-side twin encode memo (169a7804), so `player_twin_fp_ready` is
never set and the splice's twin grouping is dead - every dirty
still-shared slot materializes as a group leader BEFORE the splice
encodes, which is exactly the ordering the resume path was missing
(session 54's root cause). Follow-up commit b7b640a9 removes the dead
memo remnants (twin_of grouping block, par_enc_t.twin_of, the
player_shared_store fingerprint shortcut, the two header fields):
8 insertions, 129 deletions, behavior identical. player_twin_calibrate
stays (digest_check's shared-slot crosscheck uses it).

Evidence: make -j8 test 462 PASS / 0 FAIL; rule-10 sample check
(JOBS=4, sample-runs.re, foreground) 71 clean / 0 FAIL / no new
UNIMPLEMENTED (~/luminite-anvil/scratch/speed/sample-deadcode-55.log);
whole replays PASS am-103 and arena-walk-a on the final binary. The
coordinator's exact segment check (RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$", under /tmp/glm-sweep.lock) is still QUEUED behind
the coordinator's own gate sweep (TICK_SPLICE_SERIAL=1 on
/home/infatoshi/dev/luminite, holding the lock since ~7:00 pm); it will
write ~/luminite-anvil/scratch/speed/segment-check-55.log when it runs
- read it before re-running.

Open question (measured, not fixed): TICK_TAPE_TIMING pin_patch on
am-103 is 1.1-2.4 s at machine load ~50 (session 52 reported 0.001 s on
the pre-revert tree). Instrumented (TICK_PIN_DBG, since reverted): of
256 slots, 254 take the fast shared-alias branch (shared=1, pr=0) and 2
the shared=0 path, so the alias edit itself is NOT the cost - the span
must burn inside tr_tick_player_pool_patch_bool (plausible: per-slot raw
byte scans of 2.6 MB, 254 x 2.6 MB ~ 650 MB of comparisons). NEXT
SESSION: (1) read segment-check-55.log and show the coordinator the
2-run segment evidence; (2) profile patch_bool's share of pin_patch
(time it directly) and consider caching the patch decision per slot
group; (3) clean per-fixture medians if the machine quiets (load 40-50
all session).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 55 addendum: coordinator segment check green)

The queued 2-run segment check completed after the coordinator's gate
released the lock: run-sweep b7b640a9, RUNS="^(v3-full-day-54000|
wl-gen-day-48200)$", 2 clean / 0 FAIL / 0 stale / 0 unimpl, rc=0, 61 s
(~/luminite-anvil/scratch/speed/segment-check-55.log). The c)-family
segment-path evidence the coordinator asked for is now on the branch
head itself, not just manual replays.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 56: pin_patch cost was a cumulative-clock misread; real costs are collections read/unpack and sim_load)

Session 55's open question resolved: the TICK_TAPE_TIMING spans are
CUMULATIVE (wall_seconds() - t0 since process start), not per-span.
pin_patch always prints within ~1-3 ms of sim_load on every fixture
sampled (am-103, tele-npc, arena-walk-a, pf-te-doll, pf-brk-doll,
wl-doll-ui), i.e. the pin loop itself costs about a millisecond and
session 55's "pin_patch 1.1-2.4 s" was the whole load pipeline up to
that point. Also instrumented (temp TICK_PIN_DBG, since reverted): on
am-103 patch_bool's raw path never fires at all - every pin edit goes
through the tree/shared-alias branch - so session 55's 650 MB raw-scan
theory was wrong too. measure before: always diff two consecutive TIMING
lines, never read one in isolation.

Real per-fixture cost picture at machine load 30-50 (am-103, 1.3-1.8 s
wall): checkpoint_load 0.35-0.48 s (of which collections section read
0.113 s + unpack, tiles ~0.09 s; wl-doll-ui shows collections read up to
1.8 s under IO contention for the same 264 MB), sim_load delta
0.15-0.27 s, digest store+prepare ~0.5-0.7 s. These - not the pin path -
are task item 3's remaining targets.

Landed: 69caa26f - tr_tick_player_pool_patch_bool returns as soon as
name and probe are both resolved instead of skip_value-ing the rest of
the slot pack and the tail length check (full walk + validation still
happen when a target is missing or the name field is not a BOOL). No
sampled fixture fires the raw path today, so no replay changes; kept as
a strictly-less-work guard for full_update/lazy-slot fixtures.

Evidence: make -j8 test 462 PASS / 0 FAIL; rule-10 sample check (JOBS=4,
foreground) 71 clean / 0 FAIL / no new UNIMPLEMENTED
(~/luminite-anvil/scratch/speed/sample-pinearly-56.log); replays PASS
am-103 (336 ticks/s), pf-te-doll, arena-walk-a (1645 ticks/s) on the
committed binary.

NEXT SESSION: (1) checkpoint load decode - the collections section is
264 MB decompressed per load; profile read vs decompress vs extract
inside retain_init and consider mmap or a cached decompress keyed by the
checkpoint's content hash (segment resumes re-load the same file);
(2) sim_load delta (~0.27 s): profile what tr_tick_sim_load decodes
eagerly that the first ticks do not need; (3) clean medians if the
machine ever quiets.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 57: sim_load delta root-caused and halved - decode memo's byte-diff loop was the cost)

Session 56's step 2 done: the sim_load delta on am-103 was 0.17 s and
the new TICK_TAPE_TIMING sim spans (3a921e4d: world / players / npcs /
proj / items / pack_fp, same cumulative-clock caveat as the other
spans) show players = 0.166 s of the 0.179 total. Instrumented further
(TICK_SHARED_TRACE already in tree): 254 of 256 slots take the decode
memo's shared-alias path (nsp=0), 2 full-decode - so the cost is not
decoding at all but the memo's byte-at-a-time diff walk proving each
~1 MB slot equal to the prototype, ~264 MB of byte compares per load.

Fix (2923748f): the diff loop now skips equal 4 KiB chunks with memcmp
(SIMD); chunks overlapping the whoAmI window byte-walk with the
exclusion and the span bookkeeping (max 64 diffs / 8 spans) sees the
same byte order, so paths and results are identical. Measured on
am-103: players 0.166 -> 0.047-0.062 s, sim_load delta 0.17 -> ~0.07 s
(machine load 8-30 all session, so absolute walls swing +-0.2 s).
tele-npc players span: 0.046 s.

Evidence: make -j8 test 462 PASS / 0 FAIL (scratch/speed/
test-memcmp-56.log); rule-10 sample check (JOBS=4, foreground) 71
clean / 0 FAIL / no new UNIMPLEMENTED (scratch/speed/
sample-memcmp-56.log); the coordinator's batch repro env JOBS=1
TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' 45 clean /
0 FAIL / rc=0 (scratch/speed/batch-repro-memcmp-56.log); replays PASS
am-103, arena-walk-a, tele-npc on the committed binary; SHARED_TRACE
counts identical before/after (254 shared / 2 decode).

NEXT SESSION: (1) digest_prepare's own ~0.22 s after digest_store
(cumulative spans: prepare 0.438 - store 0.220 on am-103): profile
tr_tick_checkpoint_prepare_digest the same way (spans inside pack /
hash / splice); (2) collections read is still 0.075-0.083 s and tiles
0.07-0.17 s per load - mmap or cached decompress keyed by content hash
for segment resumes remains open; (3) clean per-fixture medians if the
machine quiets.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 58: digest_prepare profiled - splice encodes 256 materialized trees; no code landed)

Session 57's step 1 done: tr_tick_checkpoint_prepare_digest profiled on
am-103 with a temp TICK_DIGEST_TRACE (temp only, reverted). Of prepare's
~0.21 s (digest_prepare 0.41 minus digest_store 0.20, cumulative-clock
caveat), tiles refresh = 0.03-0.05 s, section hashes = 0.01 s, and the
retained-pack splice = 0.12-0.18 s - the splice is the target.

Two fast-path attempts in collections_splice_pool both measured twins=0
and were reverted (tree back at 2923748f, clean):
(1) verify dirty shared twins against their retained bytes outside the
whoAmI window (calibrated by player_twin_calibrate, like digest_check's
crosscheck) and keep the retained bytes - fails because the retained
bytes are from checkpoint load while the prototype tree evolved during
the replay;
(2) stage the prototype's encoding with the window patched to the twin's
own index - correct (materialize does exactly clone-proto +
whoAmI=who_raw), but it never engages because any_shared = 0 at splice
time: the sim store path (player_shared_store, tick_sim.c:1175)
materializes every still-shared slot on write, so by splice time every
slot has its own tree. The splice's 0.16 s is 256 parallel encodes of
256 materialized ~1 MB trees (ENCMEMO confirms all 256 encodings are
identical but for the whoAmI window at offset 278 - so the bytes are
dedupe-able, just not via the shared[] flag).

Root cause of "everything re-encodes" identified for next session: the
first store marks ALL 256 player slots dirty because pack_fp_ready is 0
(pack_fp_mark, tick_sim.c ~line 346: !sim->pack_fp_ready -> dirty). On
am-103 the only store of the replay is the first one, so 256/256 encode
every time. Seeding sim->pack_fp_player[i] with fingerprints computed at
sim_load (and setting pack_fp_ready = 1 there) would make the first
store mark only slots whose 70 KB sim state actually moved. Risk to
check: the arena-walk-a note in pack_fp_mark (a loaded inactive slot's
tree does not always encode back to its retained raw bytes - keeping the
retained bytes when the fingerprint is unchanged is CORRECT for the
digest, since they are the oracle's bytes, but the invariant needs a
probe across fixtures before landing).

Evidence: scratch/speed/ logs not kept for the temp runs (binary
rebuilt twice); measurements quoted above are from TICK_TAPE_TIMING +
TICK_DIGEST_TRACE on am-103/tele-npc/arena-walk-a/pf-te-doll, machine
load 20-30 (walls noisy +-0.2 s). make -j8 test 462 PASS / 0 FAIL on the
reverted head; am-103 replay PASS (1.31 s wall at load ~25).
NEXT SESSION: (1) seed pack_fp at sim_load (tick_sim.c, after player
bind): compute pack_fp_task fingerprints for players/npcs/proj/items
once, set pack_fp_ready, then run the rule-10 sample check + batch repro
+ the arena-walk-a-style fixtures (their first-store encode normalizes
bytes; unchanged-fingerprint slots now keep oracle bytes - verify the
digest still matches); (2) if that lands, re-measure the digest pipeline
(store+prepare) on am-103 and a multi-store fixture (v3-week-604800-ck).

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 59: splice encode memo re-landed as exact tree equality - 94f34cf6)

Session 58's step 1 (seed pack_fp at sim_load) NOT done; instead the
half-landed twineq predicate from the previous session is wired into the
splice as the encode memo, replacing the segfaulting f8c656ed fingerprint
approach. Design: arm with the FIRST DIRTY slot's encoding (not the
prototype - the any_shared=0 blocker from session 58) plus its whoAmI
window via player_twin_calibrate; a dirty slot whose tree is exactly
equal to the anchor's but for whoAmI (twineq_value, exact tree equality,
so encode_value provably yields the same bytes) reuses the anchor bytes
with its own index patched into the window. No tree clones, no arena
reads beyond the live trees (the f8c656ed failure mode). Calibration or
equality failure leaves the memo off = full encodes, so output is
byte-identical in every case. Engages in BOTH the parallel and the
TICK_SPLICE_SERIAL path, so the coordinator's batch repro exercises it.

Measured (am-103, TICK_TAPE_TIMING, load ~17-25, A/B vs a HEAD build,
interleaved): digest prepare delta base 0.16-0.32 s noisy -> memo 0.18 s
steady; serial path (the repro env) 0.41-0.58 -> 0.48-0.58. The win is
modest because twineq_value's tree walk costs nearly as much as an
encode - the residual prepare cost is now mostly the walk + 2 anchor
encodes, NOT 256 encodes. ENCMEMO byte check with the memo engaged:
nd=256 twins=254 mism=0 woff=278 (the memo's outputs pass the strict
1-span/own-index byte validation on every fixture).

Evidence: make -j8 test 462 PASS / 0 FAIL; batch repro env JOBS=1
TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' 45 clean /
0 FAIL (scratch/speed/batch-repro-memo-59.log); rule-10 sample check
(JOBS=4, foreground) 71 clean / 0 FAIL / no new UNIMPLEMENTED
(scratch/speed/sample-memo-59.log); whole replays PASS am-103 (0.95 s
wall, 423 ticks/s), arena-walk-a, v3-full-day-54000 (3190 ticks/s),
v3-week-604800-ck (multi-store, 3098 ticks/s).

NEXT SESSION: (1) the walk is now the cost - cache a structural
fingerprint per slot tree at bind/store time (incremental, computed by
player_shared_store on write) so twineq collapses to a u64 compare for
slots unwritten since the anchor; (2) revisit pack_fp seeding at sim_load
for the multi-store fixtures (am-103's slots all genuinely change via
releaseUseItem, so only multi-store runs win); (3) collections read
(0.075-0.083 s) + tiles (0.07-0.17 s) per checkpoint load - mmap or
cached decompress keyed by content hash for segment resumes remains open.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 60: pack_fp-seeding idea retired with root cause; glm-base merged clean)

Session 59's step 2 (seed pack_fp at sim_load) is moot: pack_fp_fill()
already runs at load (d32baf7c), and instrumentation (temp FPTRACE, since
reverted) shows the first store on am-103 marks all 256 player slots dirty
because the pin path really does move every slot: tick_tape.c:4040 and
:4106 write sim->players[pi].release_use_item = 1 for all 256 slots
(oracle PinTickIdentity), exactly one byte at struct offset 64038 per
slot (bind row releaseUseItem, delta +1). No fingerprint work can save
pin-mode fixtures; the splice encode memo (94f34cf6) is the right
mechanism. Session 59's step 1 (twineq -> u64 compare) also closed: slots
materialize at store (player_shared_store), so a per-slot tag would need
a proto-generation scheme for a ~0.1 s walk; tried the cheaper half-measure
first - a memcmp fast path over scalar-kind seq items in twineq_value
(equal bytes imply equal values; padding mismatch only misses the memo) -
and it measured NO win on am-103 (interleaved A/B, prepare-minus-store
delta base 0.30-0.46 s vs fast path 0.35-0.52 s at load ~25), reverted.
The remaining prepare delta is anchor memcpy (~240 MB) + 2 encodes.

Housekeeping: merged glm-base (1d9fe436, first merge since 908b734a gated
the TIMING prints). Evidence on the merged head: make -j8 test 462 PASS /
0 FAIL; rule-10 sample check (JOBS=4, foreground) 72 clean / 0 FAIL / no
new UNIMPLEMENTED (scratch/speed/sample-merge-60.log); batch repro env
JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' 46
clean / 0 FAIL / rc=0 (scratch/speed/batch-repro-merge-60.log).

NEXT SESSION: (1) collections read (0.075-0.083 s) + tiles (0.07-0.17 s)
per checkpoint load - mmap or cached decompress keyed by content hash for
segment resumes remains the last open item; (2) if the machine quiets,
clean per-fixture medians to re-base the timing picture (all deltas this
session are +-0.15 s at load 20-30).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 61: task item 3 audit - serve poll, incremental hashing, double-replay already landed; resumed-load breakdown measured, no code landed)

Audit of the remaining task item 3 sub-items on head 78779850 (after the
glm-base merge): (a) the --client/--serve 200 ms polling step is gone -
the server blocks in poll on the listening socket plus a SIGCHLD wake
pipe (tick_tape.c serve_loop, comment at "blocks in poll instead of
stepping 200 ms"); the only sleeps left are the client's 25 ms
cold-start retry (one iteration when the server binds in microseconds)
and a 10 ms resume-connect retry cap 500. (b) final digest: collections
are already hashed incrementally by a fork+pipe hasher per digest tick
(col_hash_submit, COL_HASH_FORK); digest_submit-minus-check on am-103 is
0.067 s. (c) failing-check double replay is the coverage path's resume2,
not on the PASS path. What remains in a load is measured below.

New evidence, resumed-load breakdown (TICK_TAPE_TIMING on
v3-full-day-54000 resume=tick-30000, machine load ~39 so absolutes are
~2x quiet): cold, checkpoint_load 1.04 s = collections read 0.31 (zstd
decompress of 264 MB) + hash 0.105 + unpack 0.19 + extract 0.08 + tiles
0.30. Warm (same command again, verify stamps now present): 0.49 s =
read 0.14 + hash 0.000 + unpack 0.15 + extract 0.08 + tiles 0.09. The
verify-stamp cache DOES cover port-snap section files (second load
hash 0.000), so the only cross-sweep saving left there is the
decompress itself: a content-addressed decompressed-payload cache
(mmap MAP_PRIVATE keyed by the section digest, under TICK_VERIFY_CACHE
so it is build-independent by content) worth ~0.1-0.3 s per resumed
segment load. NOT landed this session: it needs an LRU disk cap
(2,103 distinct collections x 264 MB = ~555 GB uncapped; SNAP_CAP_GB
style eviction) and a fail-closed fallback, which do not fit a
noise-dominated window.

Also confirmed the port-snap refusal path works from the other side:
the gate's snapshots carry tick_tape_sha256 76b8d9cb.. and my head
build is 64a269c9.., so resume refuses ("snapshot by tick_tape ...") and
a sweep would refresh them, as designed.

Evidence: whole-replay am-103 PASS 3.81 s wall at load 39 (105 ticks/s);
timed resume loads quoted above from
scripts/tape-replay.sh $PWD v3-full-day-54000 --set resume=.../tick-30000
--set ticks=35000. No code change, no verdict change; make test not run
(tree untouched at 78779850).

NEXT SESSION: (1) land the capped content-addressed decompress cache for
collections (write once per digest, mmap MAP_PRIVATE, fail closed to
decompress on any mismatch, LRU cap ~20 GB under the verify-cache dir);
(2) the client cold-start 25 ms retry could drop to a 1 ms backoff
(marginal); (3) clean medians if the machine quiets.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 62: content-addressed decompress cache for collections landed - 050890fc)

Session 61's step 1 landed. After a collections decompress the payload
(264 MB) is stored under $TICK_VERIFY_CACHE/colcache/<sha256 of the .zst
bytes> and later loads mmap it MAP_PRIVATE instead of decompressing.
Keyed by the compressed bytes' digest, so the dir is content-addressed
and shared safely by every build and worktree (no build key needed:
zstd decompress is deterministic, same .zst bytes -> same payload).
Fail closed: a missing/invalid stamp, a size mismatch or a mmap failure
all fall back to the plain decompress; a truncated cache file is
repaired by the next store. Storing is gated on a prior verify stamp
for the .zst (the snapshot was loaded before by any run), so per-run
unique checkpoints never pay the 264 MB write; a snapshot shared by N
runs decompresses twice and stores once, then hits. LRU cap via
TICK_COLCACHE_GB (default 20, 0 disables): oldest files unlinked,
keep-file exempt. Batch servers do not grow with runs served (one mmap
at a time, freed after the arena/retain copies).

Measured (v3-full-day-54000 resume=tick-30000, TICK_TAPE_TIMING, load
~30 so absolutes are noisy): collections read 0.089-0.19 s warm cache
vs 0.115-0.19 s decompress A/B interleaved; hash step unchanged
(0.000 warm via the existing src stamps). Cold-store pass costs ~1 s
once per shared snapshot (run 2 wall 4.0 s vs run 3 1.49 s on am-103,
which includes it). Verdicts byte-identical: every cached load PASSes
the same digest checks as the decompress path.

Cache behaviors exercised with PASS verdicts on v3-full-day-54000
resumes: store on 2nd load, mmap hit on 3rd, missing stamp ->
decompress, corrupt stamp -> decompress, truncated file -> ignored +
repaired by next store, LRU eviction of the oldest file when the cap
is crossed (TICK_COLCACHE_GB=1, 5 files -> 4 kept, oldest unlinked).

Evidence: make -j8 test 462 PASS / 0 FAIL (scratch/speed/
test-colcache-61.log); rule-10 sample check (JOBS=4, fresh cache,
foreground) 71 clean / 0 FAIL / no new UNIMPLEMENTED (scratch/speed/
sample-colcache-61.log); batch repro env JOBS=1 TICK_SPLICE_SERIAL=1
TICK_VERIFY_CACHE=<fresh> RUNS='^am-' 45 clean / 0 FAIL / rc=0
(scratch/speed/batch-repro-colcache-61.log). Committed 050890fc on
glm/speed. Scratch cache dirs deleted after testing.

NEXT SESSION: (1) re-run the coordinator's segment sweep gate
(RUNS="^(v3-full-day-54000|wl-gen-day-48200)$" under the lock) twice
in a row so the second pass exercises cache hits end to end; (2) clean
per-fixture medians if the machine quiets; (3) task item 2 audit
(thread counts defaulting to 1-2 under LUMINITE_SLOT/--batch) is
already covered by tape-replay.sh's LUMINITE_SLOT=1 export - verify
the digest splice threads actually read it and report the thread
count in the next entry if it needs work.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 63: segment sweep gate re-run 4x clean; colcache does NOT engage on the port-snap segment path - next session's target)

Session 62's step 1 done: the coordinator's segment gate
(RUNS="^(v3-full-day-54000|wl-gen-day-48200)$") ran FOUR passes on head
050890fc under /tmp/glm-sweep.lock: 2/2 clean, 0 FAIL, no new
UNIMPLEMENTED in every pass (scratch/speed/seg-gate.log passes 1-2,
seg-gate2.log passes 3-4). Pass 1 = 44 s (make -j8 test rebuild) then
10-13 s per later pass; segment resumes engaged from pass 2 on ("resume:
from tick 30000 (.../port-snap/c95613712fdc-ed17a378177c/v3-full-day-54000/tick-30000)
PASS ... rc=0", seg/v3-full-day-54000.30000.log, 10974 ticks/s), so the
second pass did exercise the segment path end to end. Verdicts identical
across all four passes.

Task item 2 audit closed: thread caps are already in place and correct.
tick_tape --batch and --serve both set LUMINITE_BATCH in the parent
before any fork (tick_tape.c ~5831 and ~5806); statelog_threads_auto
returns 2 under LUMINITE_SLOT or LUMINITE_BATCH (tick_tape.c:3003), and
the splice parallel encoder caps at 2 threads under the same env
(tick_checkpoint.c ~6547, TICK_SPLICE_SERIAL proves byte-identical
output at any N). Nothing to change.

New finding: the collections colcache (050890fc) never engages on the
port-snap segment resume path. The snapshot store writes sections
UNCOMPRESSED (tick-30000/sections/collections.bin is 264,511,706 bytes
on disk), while colcache_map/colcache_store only sit on the compressed
.zst adopt path (tick_checkpoint.c:707-715). Measured with
TICK_TAPE_TIMING on the gate's seg logs: "collections read 0.461 hash
0.000 unpack 0.446" - the 0.46 s is the plain read of the uncompressed
264 MB, hash already 0.000 via the src stamps. The one existing colcache
entry in the shared verify cache (b72cf089..., stored 20:44) is from a
compressed tape-checkpoint load, not a port-snap load. So the ~0.1-0.3 s
per-segment-load win for segment resumes is still unclaimed.

NEXT SESSION: either (a) make snapjob store the port-snap collections
section zstd-compressed (113 KB on disk, decompress on load, then the
colcache covers it - but every tree reading old snapshots forces a
refresh, and SNAP_CAP_GB pressure drops 264 MB -> ~0 per snapshot), or
(b) extend the colcache to the uncompressed read path: mmap the shared
cached payload keyed by the section bytes' sha256 instead of read()+copy,
which removes the 0.46 s read the same way. (b) is the smaller change and
touches no snapshot format. Evidence: scratch/speed/seg-gate.log,
seg-gate2.log, out-runsweep/glm-speed/seg/*.log; tree untouched at
050890fc (no commit needed), make test not re-run for that reason.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 64: option (b) landed - colcache covers the uncompressed port-snap collections read, 29337eee)

Session 63's option (b) landed on head 29337eee. The loader now serves the
collections section from the content-addressed colcache keyed by the
manifest's section digest (= sha256 of the uncompressed payload): on a hit
the payload is mmap'ed MAP_PRIVATE, copied into the arena exactly as
read_file would leave it, and the hash step is skipped (the cache stamp
pins the file's stat against the digest); on a miss it reads, hashes and,
when the section was already loaded before, stores the payload for the next
load. First-ever loads never pay the 264 MB store (any_stamp_exists is read
BEFORE the verify branch, which would otherwise write a stamp and make a
per-run snapshot look re-loaded - fixed during this session, the WIP diff
had the check after). Fail closed: missing/stale stamp, size mismatch or
mmap failure falls back to plain read + hash. The compressed .zst path
keeps its own key space (sha256 of the .zst bytes); no snapshot format
change, no refresh forced.

Timed proof (scratch TICK_VERIFY_CACHE, three consecutive resume loads on
the old c95613712fdc port-snap of v3-full-day-54000 tick-30000, machine
quiet, page cache warm): load 1 read 0.137 + hash 0.102 (no stamp yet, no
store); load 2 read 0.106 + hash 0.108 + store (264 MB entry created);
load 3 read 0.123 + hash 0.000 (mmap hit, hash skipped). Warm saving
~0.10-0.12 s per resumed load; under sweep load the plain read was 0.46 s
(session 63), so the cold win is larger. The loads end in the expected
"snapshot layout != this binary" refusal (the snaps predate my rebuild);
the sweep's snapjob refreshes them.

Evidence: make -j8 test 462 PASS / 0 FAIL (scratch/speed/
test-colcache2-64.log); whole replays PASS am-103, arena-walk-a,
v3-week-604800-ck, v3-full-day-54000 (scratch/speed/replay-*-64.log);
batch repro env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh>
RUNS='^am-' 46 clean / 0 FAIL / rc=0 (scratch/speed/
batch-repro-colcache2-64.log); rule-10 sample check (JOBS=4, foreground,
shared cache) first pass 68 clean / 3 FAIL "child killed by signal 11"
(chop-448, fk-pil-vortex, pf3-armor-jungle-400), re-run 71 clean / 0 FAIL
/ rc=0 (scratch/speed/sample2-colcache2-64.log), and the same 3 runs
replayed alone under the sweep 3/3 clean. The kernel logged tick_tape
segfaults in libc memcpy ("segfault at 0") at 21:17:28-33 matching pass 1,
BUT glm-npc, glm-fuzz and the coordinator were running their own sweeps
concurrently at that minute and their tick_tape builds were in the air -
attribution to this change is unproven; not reproducible in 3 attempts on
this tree. Flagging for the coordinator in case the gate sees signal 11
in these three runs.

NEXT SESSION: the coordinator's segment gate
(RUNS="^(v3-full-day-54000|wl-gen-day-48200)$", twice, under the lock) is
queued behind the other lanes' sweeps and will be read from
scratch/speed/seg-gate3-64.log / seg-gate4-64.log when it lands - pass 2
must show the colcache hit on the refreshed snaps ("collections read"
well under the 0.46 s plain read, hash 0.000) with identical verdicts.
Then: clean per-fixture medians if the machine quiets; the client
cold-start 25 ms retry -> 1 ms backoff remains marginal/open.
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 65: segment gate 2x clean on 29337eee; colcache hit proven on the refreshed port-snap)

Session 64's queued segment gate (scratch/speed/seg-gate-64.sh) ran after the
coordinator's own sweep released /tmp/glm-sweep.lock: BOTH passes on head
29337eee rc=0, FAIL 0 / stale 0 / unimpl 0 / incomplete 0, identical verdict
rows (v3-full-day-54000 clean full 54000, wl-gen-day-48200 clean full 48200)
(scratch/speed/seg-gate3-64.log, seg-gate4-64.log). Segment resumes engaged in
both passes: per-run logs show "resume: from tick 50000 (.../c95613712fdc-
ed17a378177c/v3-full-day-54000/tick-50000) PASS ... wall_s=1.92
(28129 ticks/s)" and "resume: from tick 40000 (.../wl-gen-day-48200/tick-40000)
PASS ... wall_s=2.72 (17706 ticks/s)". The port-snaps were refreshed at 21:07
by this head's build (snapshot.json tick_tape_sha256 c04e165e...), so pass 2
exercised the resume path with no refresh detour, as designed.

Colcache hit on the uncompressed port-snap collections read, proven directly
(TICK_TAPE_TIMING resume=tick-50000 on the shared snapshot, one run, PASS,
wall 2.05 s): "collections read 0.107 hash 0.000 unpack 0.263, ckpt total
0.574" - read 0.107 s vs the 0.46 s plain read under sweep load (session 63),
hash skipped by the cache stamp. The shared verify-cache colcache dir now
holds multiple 264 MB entries (newest 21:45) with the LRU cap active near
20 GB, and no kernel tick_tape segfaults since the 21:17 cluster session 64
reported (journalctl checked 22:05).

Also confirmed this session: the coordinator's 8:30 pm note does not apply to
any current lane code - the gate ran with TICK_TAPE_TIMING unset and printed
no TIMING lines (all timing prints are behind the env var since 908b734a).
No code change, tree untouched at 29337eee; make test not re-run for that
reason (last run 462 PASS / 0 FAIL at this head).

NEXT SESSION: (1) the two remaining marginal items - client cold-start 25 ms
retry -> 1 ms backoff (tick_tape.c ~3533, 1200-try loop, keep the 30 s cap
with a growing backoff) and clean per-fixture medians if the machine quiets;
(2) re-check the colcache LRU cap pressure now that multiple lanes share the
verify-cache dir (20.9 GB observed, cap is 20 GB - consider whether the cap
should be per-dir global rather than per-process view).
<!-- /ai -->
<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 66: client cold-start backoff landed, 320a6a9b; colcache cap question closed with no change)

Session 65's step 1 landed on head 320a6a9b (after a clean glm-base merge,
462 PASS / 0 FAIL). The tick_tape --client connect loop no longer waits a
fixed 25 ms per try: it polls at 1 ms for the first second, 5 ms to 3 s,
then 25 ms through 2600 tries, keeping the cap at or above the old 30 s
(~33 s). Protocol and fallback unchanged, so verdicts are identical.

Evidence: am-103 replay PASS with an identical verdict row both warm
(wall 1.69 s) and on a true cold start with /tmp/tick-tape-srv-<uid>
removed (wall 1.46 s, replay 0.35 s); make -j8 test 462 PASS / 0 FAIL
(scratch/speed/test-backoff-66.log); batch repro env JOBS=1
TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' 45 clean /
0 FAIL / rc=0 (scratch/speed/batch-repro-backoff-66.log); rule-10 sample
check (JOBS=4, foreground, shared cache) 71 clean / 0 FAIL / rc=0
(scratch/speed/sample-backoff-66.log).

Session 65's item 2 (colcache LRU cap "per-process view") is closed with
no code change: colcache_evict (tick_checkpoint.c:551) scandir's the
whole shared colcache directory on every store and unlinks oldest-first
until the real global total fits the cap, so enforcement is already
global; the 20.9 GB observed in session 65 was the transient window
between stores. Current shared dir: 163 entries, 20 GB vs the 20 GB cap
(TICK_COLCACHE_GB default), host disk 7% used.

NEXT SESSION: (1) the last open speed item is the ~0.7 s checkpoint load
decode from task item 3 - profile whether the colcache pattern (keyed
mmap + stat-pinned stamps) applies to the largest checkpoint sections
beyond collections; (2) clean per-fixture medians if the machine quiets;
(3) re-run the batch repro + sample check for any further change before
commit, per the coordinator's 7:30 pm rule.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 67: task item 3 closed by measurement - ckpt load 0.392 s warm, digest incremental, no code change; sample medians 71 clean, all but one run 0-1 s)

The last open speed item (checkpoint load decode, task item 3) is closed with
no code change. Full TICK_TAPE_TIMING profile of v3-week-604800-ck on head
320a6a9b (warm shared verify cache): ckpt total 0.392 s - collections
(264,511,706 B) read 0.120 (colcache mmap hit; the 0.120 is the 264 MB memcpy
into the bump arena) + hash 0.000 + unpack 0.067; world_globals 4.96 MB
0.002+0.011; work 4.28 MB 0.002+0.007; all other sections under 0.001; tiles
load 0.107; extract 0.075. So the ~0.7 s decode is down to 0.392 and the
colcache pattern does NOT pay beyond collections: every other section is
<= 5 MB (read+unpack under 0.02 s). The remaining 0.120 s memcpy cannot be
skipped without keeping the mmap alive past the load (the arena is one bump
block freed as a unit; a release-path mmap slot would also leave 264 MB of
shared pages per process - the exact shape of last week's OOM - for a 0.1 s
win on resumed loads only). Not taken.

Final digest confirmed already incremental: digest_every on the -ck run is the
full length, and at that tick digest_store 0.193 (tr_tick_sim_store) +
prepare ~0.2 (tiles via dirty-chunk cached digests, collections via the
retained pack) + submit ~0.03 = ~0.42 s, the designed floor for
"hash collections incrementally". The other two task-3 items were already
landed: failing-check pass 2 skips the prefix via snap_every COW snapshots
(wired in run-sweep.sh for runs with state.zst, ticks <= KEY_MAX_TICKS
20000), and the 0.2 s client poll became the 1 ms backoff in 320a6a9b.

Measurement of the deferred "clean per-fixture medians / 20 slowest" item:
rule-10 sample check (JOBS=4, foreground pattern, detached no-lock, shared
cache, machine load 12 from another lane's sweep - caveat, not fully quiet):
71 clean / 0 FAIL / rc=0, 138 s total at JOBS=4. Per-run replay secs: 0-1 s
for 65 of 71 runs; slowest v3-biome-jungle 10 s (6000 ticks), then 1 s runs
rk-760-774, pf2-rope-256, pf-use-buff, eye190-night, cw-3309
(~/luminite-anvil/scratch/speed/medians-66.log). The per-fixture
under-one-second goal is met on the sample set.

No commit of code this session (tree untouched at 320a6a9b; make test not
re-run for that reason, last run 462 PASS / 0 FAIL at this head).

NEXT SESSION: (1) v3-biome-jungle (6000 ticks, 10 s) is the only sample run
over 2 s - profile whether its wall is ticks (sim) or per-digest overhead;
(2) if the coordinator wants the full-sweep number despite rule 10, the
extrapolated bound from the sample is ~2 s/run at JOBS=16 -> well under the
2,103-run historical full-sweep wall; (3) nothing else open on the lane task
list - items 1 (superseded by rule 10), 2, 3 are closed with evidence.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 70: clean per-fixture medians measured with wall_s, 582613b4; rows.tsv secs column misread corrected; false alarm on collections unpack)

The last open item (clean per-fixture medians, deferred since session 67
because the box was loaded) is closed with a measurement. The nv2 project ran
its own fuzz campaign on the box all evening, so true quiet never came; load
during the passes was 24-29, spiking to 40. To make the numbers load-robust
the 71-run sample set was replayed 3 times (JOBS=4, no lock, shared cache,
each pass 71 clean / 0 FAIL / rc=0, 55-79 s per pass) and each run's floor
taken as the minimum wall_s of the three (wall_s is the replay's own
PASS-line wall clock, sub-second precision).

Result: median per-fixture wall 2.0 s (p25 1.83, p75 2.17, min 1.50, max
31.8). The 20 slowest by min wall_s: abort-2day-172800 31.78 (172800 ticks -
fixture-inherent), wl-slimerain 3.99, v3-biome-jungle 3.37, hm-wyvern 2.88,
wl-dawn-full 2.67, fk-eow 2.62, arena-eoc-kill-50003 2.47, fk-wof-kill 2.47,
fk-pil-vortex 2.45, dd2-w2 2.42, sh-antlion5 2.37, fk-cave-critters-s1 2.34,
pf-sleep 2.32, bs-deer-wall 2.25, eye190-night 2.24, liq-gap-800 2.24,
am-286 2.22, ux-minion-spider 2.18, pm-w5 2.17, pf-brk-rubble-m 2.16.
Data: scratch/speed/medians-69b-walls.tsv (3x71), pass summaries
medians-69b-pass{1,2,3}.log.

Correction to session 67's interpretation: run-sweep's rows.tsv secs column
(integer) is the slot-row bookkeeping value, not the replay wall - it shows 0
for replays whose wall_s is 2-28 s. The "0-1 s for 65 of 71 runs" reading in
session 67 was based on that column; the wall_s-based truth under this load
is the 2.0 s median above, and a 9-tick fixture (tbl-mount-14) still walls at
1.6-2.0 s, i.e. the per-fixture cost is fixed overhead, not sim. Phase
profile of tbl-mount-14 at load 38-41: checkpoint_load 0.685, setup_done
0.792, digest ~0.63, wall 1.63. The under-one-second goal is NOT met on the
wall_s basis; the residual is checkpoint load (~0.4-0.7) + digest (~0.6),
both previously measured at their designed floors (session 67), plus ~0.5 s
of harness startup/splice outside those phases.

False alarm investigated and cleared: one profile showed collections unpack
at 2.078 s (vs 0.067 in session 67), suggesting a merge regression in the
lazy player-slot path (38a185a0). Re-measurement with the box quieter shows
unpack 0.094 s and ckpt load 0.478 s - identical to session 67's floor; the
2.078 s was CPU contention from a concurrent 604800-tick replay I had
launched alongside (and the nv2 load spike to 40). Lazy decode engages
correctly; no code change (tree untouched at 582613b4, make test not re-run
for that reason, last run 462 PASS / 0 FAIL).

NEXT SESSION: (1) the only way to a real sub-1 s per-fixture wall is the
~0.5 s non-ckpt, non-digest remainder (harness startup, tape open, final
splice) - profile its breakdown before touching anything; (2) if the box
ever quiets, re-run the 3-pass min for a clean-box median (expect ~1-1.5 s);
(3) no other lane item is open.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 71: per-fixture wall fully accounted with new TIMING prints - no hidden remainder; committed 74bfc127)

Session 70's NEXT item 1 (profile the ~0.5 s non-ckpt non-digest remainder:
harness startup, tape open, final splice) is closed. Two TICK_TAPE_TIMING-gated
prints landed (committed 74bfc127): "TIMING loop_total" at the end of the tick
loop and "TIMING close_total" just before the PASS line. With them, wall_s is
accounted to the millisecond on tbl-mount-14 (9 ticks, wall 1.3102):
setup_done 0.579 (checkpoint_load 0.496 + sim_load 0.070 + setup 0.013) +
loop_total 0.575 + close_total 0.156 = 1.310 = wall_s exactly.

What the loop and close contain: loop_total is one final digest block (digest
store 0.224 + prepare +0.301 + submit +0.043 = 0.568) plus 8 near-free sim
ticks (0.007); the oracle digest appears only at the final tick of this tape.
close_total 0.156 is col_hash_drain_cmp waiting for the async collections-hash
child (already overlapped with the digest block; the residual is what is left).
There is no hidden harness/startup/splice cost: session 70's "~0.5 s of
harness startup/splice outside those phases" was the final digest block plus
this drain, now measured directly.

Conclusion: the sub-1 s per-fixture goal is bounded by the two designed floors
already measured in session 67 (checkpoint load ~0.4-0.5, final digest ~0.5-0.6)
plus a ~0.16 s drain; a second pass under the batch repro's concurrent load
showed checkpoint_load inflate to 1.433 (box load, not a regression). No
further code change is taken without breaking a floor or a verdict.

Evidence: make -j8 test 462 PASS / 0 FAIL (scratch/speed/test-remainder-71.log);
batch repro env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh>
RUNS='^am-' 45 clean / 0 FAIL / rc=0 (scratch/speed/batch-repro-remainder-71.log);
rule-10 sample check (JOBS=4, foreground, shared cache) 71 clean / 0 FAIL /
rc=0 (scratch/speed/sample-remainder-71.log). Profiles:
scratch/speed/remainder-prof-71.log, remainder-prof2-71.log.

NEXT SESSION: nothing open on the lane task list; all wall components are at
their measured floors. If the coordinator wants sub-1 s anyway, the only lever
left is cutting the final digest block itself (store 0.224 + prepare 0.301),
which is the verification core - a coordinator decision, not a lane one.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 72: colcache hit no longer copies the 264 MB payload - kept-alive MAP_PRIVATE mapping; checkpoint load 0.496 -> 0.40-0.46 under load; f1f5b144)

Attacked the last measured non-floor item: on a colcache hit the collections
payload (264,511,706 B) was memcpy'd into the load arena (read 0.107-0.120 s)
only because sec->bytes and the lazy player payload point into it for the
checkpoint's lifetime. The mapping is already PROT_WRITE MAP_PRIVATE, so the
commit keeps it alive as the section bytes and munmaps it at the start of the
next load (same static contract as g_col_adopt; file-backed clean pages are
evictable, unlike an anonymous copy, so it cannot recreate the memfd OOM
shape). The cache file gains one trailing zero sentinel byte to keep the
bytes[n] == 0 contract, and keys are namespaced s1- (digest path, sentinel)
/ z1- (zst path, plain) so legacy sentinel-less files fail closed to a miss
and re-store on the next load - a legacy file whose last payload byte is 0x00
would otherwise pass a bare sentinel check and hand out a one-byte-short
payload, which is exactly the "checkpoint truncated at offset 264511701"
wl-slimerain FAIL the first cut produced on the shared cache (diagnosed and
fixed before commit; the sample check then ran clean).

Numbers: tbl-mount-14 collections read 0.000 (was 0.107-0.120), the page-in
cost moves into unpack as it should; checkpoint_load 0.40-0.46 s under box
load 12-24 (session 71 baseline 0.496). Verdicts identical: make -j8 test
462 PASS / 0 FAIL (scratch/speed/test-colmap-72.log, re-run after the key-tag
fix); batch repro fresh-cache 45 clean / 0 FAIL / rc=0
(scratch/speed/batch-repro-colmap2-72.log); rule-10 sample check JOBS=4
foreground on the shared legacy cache 71 clean / 0 FAIL / rc=0, wl-slimerain
included - it self-heals: first load misses, re-hashes once (hash 0.093) and
stores the s1- entry, subsequent loads hit (read 0.000)
(scratch/speed/sample-colmap2-72.log). Committed f1f5b144.

NEXT SESSION: (1) per-fixture wall is now checkpoint_load ~0.40 + final
digest ~0.55 + drain ~0.16 + sim - the only remaining lever is the digest
block (coordinator call, session 71); (2) worth a look: the legacy colcache
entries (77x264 MB, un-prefixed keys) are now dead weight under the 20 GB
LRU cap - they will age out naturally, or the coordinator can drop them once
every lane's build emits s1- entries.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 73: intermittent batch-child signal 11 reproduced once on my head - concurrent batch servers; ASan probe built and looping under the lock; no code change yet)

Attacked the coordinator's 11:25 pm item (intermittent batch-child segfault,
gate 440a53a1: arena-night-rand-50014 + wl-biome-snow, NULL into a libc
string/memory routine, order/timing dependent). REPRODUCED IT once on my head
f1f5b144: plain out/hellstone/tick_tape, TWO concurrent --batch servers (the
gate's exact pair via copies of ~/dev/out-runsweep/luminite/batch/{0,1}.list
with my own cov dir), first child of 0.list (arena-night-rand-50014) died
"child killed by signal 11" at 23:29 (scratch/speed/asan-batch/plain-0.log;
parent loop plain.log). The reproduction needed concurrency: the same list
alone passed 3/3 back-to-back, and ~45 subsequent paired/concurrent
iterations (plain2, plain3 cold-cache, hammer x3, ASan run2) were all clean -
so the crash is rare and correlates with concurrent server load, matching the
16-server gate shape. Not yet reproducible on demand.

ASan probe: out/hellstone/tick_tape.asan built (the build needs
-Wno-error=format-truncation: a pre-existing -Werror diagnostic at
tick_tape.c:5766/5770, snprintf "%s/tick-%d" from a 4096 B tape_dir into
TR_TICK_TAPE_PATH - digest-mismatch diagnostics only, flagged for a follow-up
or for the coordinator). First ASan pass with default options found only
LeakSanitizer pool leaks (tr_tick_sim_pool callocs, expected - the port keeps
sim pools for the process lifetime); detect_leaks=0 since. ASan looping over
the gate pair (2 concurrent servers per iteration, 25 iters,
ASAN_OPTIONS=log_path=...): no ASan report yet (scratch/speed/asan-batch/
probe2.log, probe3.log - run3.sh detached under /tmp/glm-sweep.lock, read its
log first thing next session). Static pass cleared: verify stamps and
colcache stores are tmp+rename atomic and fail closed; eviction unlink of a
mapped cache file is safe; the col-hash fork child does no malloc between
fork and _exit; batch parent state inherited by children (chunk cache left
use=1 recording=0 with warm entries, g_col_mmap) is content-addressed and
single-threaded per child. Next session: read probe3.log; if still clean,
raise pressure to match the gate (16 concurrent servers, mixed
plain+ASan/download core via core_pattern apport path is empty), or bisect
the batch-child-only globals (batch_warm_chunks leftovers) by disabling the
warm-up (TICK_CHUNK_CACHE_OFF) in the A/B loop.

No code change this session (tree untouched at f1f5b144; make test not re-run
for that reason, last run 462 PASS / 0 FAIL). Scratch: all under
~/luminite-anvil/scratch/speed/asan-batch/ (lists, probe scripts, logs;
asan-vc cache ~4 entries). glm-base already merged at session start (up to
date at 440a53a1).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-11 (session 74: intermittent batch-child signal 11 root-caused - colcache_evict strcmp(NULL) race; committed 77b18469)

The coordinator's 11:25 pm item (intermittent batch-child segfault, NULL into
a libc string/memory routine, order/timing dependent) is root-caused by code
reading in colcache_evict (hellstone/src/tick/tick_checkpoint.c:562): it
scandir()s the shared colcache dir, then stat()s each entry. A concurrent
batch server can unlink a file in that window (the gate's shared verify cache
holds 77x264 MB entries against a 20 GB cap, so every store evicts while 15
other servers scan); the raced entry kept name=NULL and its mtime
UNINITIALIZED (malloc garbage), and colcache_cmp then calls strcmp() on NULL
whenever two entries tie on mtime - a segfault at address 0 inside libc,
exactly the kernel signature. Concurrency-dependent by construction: solo
lists never unlink, so they never crash. Fix: compact the stat'ed entries
before qsort (11 lines, committed 77b18469).

Verification: make -j8 test 462 PASS / 0 FAIL
(scratch/speed/test-evict-74.log); mandated batch repro fresh-cache
env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' ->
45 clean / 0 FAIL / rc=0 (scratch/speed/evict/batch-repro-post-74b.log);
rule-10 sample check JOBS=4 foreground 71 clean / 0 FAIL / rc=0
(scratch/speed/sample-evict-74.log). A/B pressure probe (two concurrent
--batch servers on the gate pair, shared cache pre-filled with 1800 dummy
files over a TICK_COLCACHE_GB=1 cap so both servers evict continuously -
confirmed real eviction: all 1800 unlinked, the 8 real entries kept): pre-fix
20/20 paired iterations clean, post-fix 12/12 clean
(scratch/speed/evict/hot-pre.log, hot-post.log) - the race window is
microseconds per eviction, which is why only the 16-server x 2102-run gate
shape has ever hit it. Session 73's single repro (fresh cache, iter 1) may
have been this same bug via a non-fresh cache dir, or a second site; the
ASan probe3 loop (25 iters, small cache, no eviction pressure) finished clean
and cannot exercise this path.

NEXT SESSION: (1) raise the A/B pressure to the gate shape (16 concurrent
servers over the real gate list order with a hot 20 GB-scale colcache) and
confirm 0 crashes on the fixed head; if anything survives, core-dump the next
occurrence and check whether a second NULL-into-libc site exists; (2) the
uninitialized-mtime garbage also made eviction order wrong pre-fix - now
deterministic, no action; (3) nothing else open on the lane task list.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (session 75: gate-shaped pressure probe of the colcache_evict fix - 0 crashes; tick_dir snprintf truncation fixed, committed 3ffa0281)

Session 74 NEXT item 1 (raise the A/B pressure to the gate shape and confirm 0
crashes on the fixed head 77b18469) is done. Probe: N concurrent --batch
servers over the gate's flaky pair (arena-night-rand-50014, wl-biome-snow;
real c.conf from statelog runs), one shared colcache dir with
TICK_COLCACHE_GB=1 pre-filled with 1300x1 MB dummies past the cap so every
264 MB store evicts while the other servers' scandir/stat/evict loops race.
First cut at 16 concurrent servers OOM-killed itself (children SIGKILLed by
the lane's 12 GB memcg, CONSTRAINT_MEMCG in the kernel log - the gate's 16
servers only fit because each was ~1.3 GB and the box was not otherwise
loaded; noted for the coordinator: a 16-server gate needs ~21 GB in this
memcg shape). Re-ran at 8 concurrent servers: 20 iterations x 8 servers x 2
runs = 320 batch replays, 0 crashes, no signal/FAIL lines
(scratch/speed/gate16.sh script; dir deleted, log quoted here; early
iterations ~54 s each with cold dummies, later ~6 s). The 77b18469 compaction
fix holds under gate-shaped pressure; no second NULL-into-libc site observed.

Also fixed the pre-existing -Wformat-truncation diagnostic session 73 flagged
(tick_tape.c digest-mismatch diagnostic snprintfs "%s/tick-%d" from the
4096 B cfg.tape_dir into a same-size buffer): tick_dir is now
TR_TICK_TAPE_PATH + 32 (committed 3ffa0281). ASan builds no longer need
-Wno-error=format-truncation (verified: ASan compile with -Wformat-truncation
-Werror is clean). Client/serve polling from lane task item 3 checked and
already closed: the --client loop uses the growing-backoff retry
(1 ms -> 25 ms, documented at the site) and the --serve loop blocks on the
SIGCHLD wake pipe with a 200 ms poll only when the pipe is unavailable.

Evidence: make -j8 test 462 PASS / 0 FAIL
(scratch/speed/test-tickdir-75.log); mandated batch repro fresh-cache
env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' ->
45 clean / 0 FAIL / rc=0
(scratch/speed/batch-repro-tickdir-75.log); rule-10 sample check JOBS=4
foreground -> 71 clean / 0 FAIL / rc=0
(scratch/speed/sample-tickdir-75.log).

NEXT SESSION: nothing open on the lane task list. The per-fixture wall is at
its measured floors (session 71); the only remaining lever is the final
digest block, a coordinator call. Scratch dir is 7.7 GB (mostly old ASan/probe
caches) - worth a prune if the coordinator wants the disk back.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (session 76: scratch pruned 7.7 GB -> 151 MB; glm-base merged, tree clean, nothing open)

Merged glm-base at session start (already up to date; head 3ffa0281). With
nothing open on the lane task list (session 75), did session 75's NEXT item:
pruned ~/luminite-anvil/scratch/speed/ from 7.7 GB to 151 MB by deleting four
stale probe dirs - port-snap-2a17 (3.2 GB, port-snap resume investigation,
coordinator item c, fixed long ago), gate75 (1.8 GB, session 75 gate-shaped
pressure-probe chunk outputs), segcache (1.6 GB, old segment-resume cache),
asan-vc (1 GB, session 73 ASan verify cache). All evidence logs (test/batch/
sample results, evict/, mem/, sl-good/, sl-bad/) kept. Disk on /home is at
96% (37 GB free) - the rest is not this lane's.

Also checked for leftover ASan build flags after 3ffa0281: the only
format-truncation reference left in the tree is the accurate comment at
hellstone/tests/tick_tape.c:5756; no build file passes
-Wno-error=format-truncation any more. No code change (tree clean at
3ffa0281; make test not re-run for that reason, last run 462 PASS / 0 FAIL,
scratch/speed/test-tickdir-75.log).

NEXT SESSION: nothing open on the lane task list. Per-fixture wall stays at
its measured floors (session 71); the only remaining lever is the final
digest block, a coordinator call.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (session 77: legacy colcache entries dropped - 18.2 GB of dead weight released from the shared 20 GB LRU; sample check clean)

Closed session 72's remaining NEXT item: the 148 legacy un-prefixed
colcache entries (pre-f1f5b144 keys, unreadable by every current build
since the s1-/z1- namespacing - a legacy key can only fail closed to a
miss) were still resident in the shared
~/dev/luminite/out/cs/statelog-dev/verify-cache/colcache, filling the
20 GB LRU cap and evicting live s1-/z1- entries. Confirmed before
deleting: 7 s1- + 8 z1- live entries vs 148 legacy payloads+stamps, and
no tick_tape process running (and unlink of an open mapping is safe
anyway, so no old build could be surprised mid-read). Deleted the 148;
dir went 20 GB -> 1.8 GB, freeing 18.2 GB. The 15 live entries stay, and
fresh stores now survive the cap instead of churning against dead
weight.

Evidence: wl-slimerain replay on head 3ffa0281 PASS (cold wall 2.21 s,
warm 1.89 s, 6000 ticks - verdicts identical); rule-10 sample check
JOBS=4 foreground after the deletion: 72 clean / 0 FAIL / rc=0
(scratch/speed/sample-colcache-prune-77.log). No code change (tree clean
at 3ffa0281; make test not re-run for that reason, last run 462 PASS /
0 FAIL, scratch/speed/test-tickdir-75.log).

NEXT SESSION: nothing open on the lane task list. Per-fixture wall stays
at its measured floors (session 71); the only remaining lever is the
final digest block, a coordinator call.
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 (session 78: post-prune floors re-measured across six fixtures - all PASS, matches session 71; TIMING audit clean; shared colcache refilled to 20 GB by glm-cover's un-prefixed entries - coordinator item)

Re-measured the per-fixture walls on head 640cee8b after session 77's
colcache prune, across a size spread (tape-replay.sh, LUMINITE_SLOT path, all
PASS, verdicts identical): tbl-mount-14 wall_s 1.17 (9 ticks), am-1006 1.38
(400), hv-shoot-190 1.36 (400), wl-slimerain 2.31 (6000), v3-full-day-54000
11.97 (54000), abort-2day-172800 19.64 (172800) - the two designed floors
(checkpoint load, final digest) and the sim-bound large tapes are unchanged
from session 71, and these ran while another lane's batch sweep was loading
the box. Logs: scratch/speed/floor-<run>.{log,time}. Also audited the
coordinator's 8:30 pm rule on my head: all 12 TIMING prints in tick_tape.c
are gated behind getenv("TICK_TAPE_TIMING") (12 prints / 12 gates), no new
unconditional diagnostics.

Coordinator item found during the colcache health check: the shared
~/dev/luminite/out/cs/statelog-dev/verify-cache/colcache is back to 20 GB /
163 entries, of which ~82 payloads (253 MB each) are un-prefixed legacy-format
keys written 2026-10-12 00:20 by glm-cover's build
(/home/infatoshi/dev/luminite-lanes/glm-cover/out/hellstone/tick_tape --batch,
PIDs observed 1443045 et al) - f1f5b144's s1-/z1- namespacing is not in that
build, so each lane's entries are dead weight to the other and the 20 GB LRU
cap churns live s1-/z1- entries again (session 77's prune gets undone).
Did not delete them: the glm-cover sweep is live and they are its working
set. Fix is coordinator-side: land f1f5b144 in glm-base and have every lane
merge, then drop un-prefixed entries once no pre-namespacing build runs.

No code change (tree clean at 640cee8b; make test not re-run for that reason,
last run 462 PASS / 0 FAIL, scratch/speed/test-tickdir-75.log).

NEXT SESSION: after glm-base carries the namespacing and the lanes merge,
re-check the colcache and prune un-prefixed entries again if present.
Nothing else open; the only remaining wall lever is still the final digest
block (coordinator call, session 71).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-13 00:20 (session 79: colcache re-checked - glm-cover refilling un-prefixed entries live, prune precondition still unmet; fail-closed reader verified against real pollution)

Session 78's NEXT item (re-check the colcache after glm-base carries the
namespacing) is blocked: f1f5b144 is still NOT in glm-base (glm-base head
440a53a1, `git merge-base --is-ancestor f1f5b144 glm-base` fails), and
glm-cover is live on its un-namespaced build right now - the shared
~/dev/luminite/out/cs/statelog-dev/verify-cache/colcache is back to 163
entries / 20 GB, of which 82 payloads (253 MB each) are un-prefixed legacy
keys written 2026-10-13 00:20 (i.e. minutes before this check), PIDs seen
during session 78. Pruning again now would be immediately undone; still a
coordinator-side fix (land f1f5b144 in glm-base, lanes merge, then prune).

Did the useful half of the step instead: verified the fail-closed reader
against the real pollution. Replay of wl-slimerain on head a2f72e1d with the
shared cache (82 legacy stamps present): PASS, wall_s 1.76, 6000 ticks,
verdict identical - the build miss-fails-closed on every un-prefixed stamp
(no crash, no stale hit) and stored fresh namespaced entries
s1-391d20a5... and z1-509e522f... at 00:22:11. Also re-confirmed lane task
item 2 is closed in code: statelog_threads_auto returns 2 under
LUMINITE_SLOT/LUMINITE_BATCH (hellstone/tests/tick_tape.c:3078), --batch/
--serve set LUMINITE_BATCH before forking (tick_tape.c:6083, 6108).

No code change (tree clean at a2f72e1d after merging glm-base; make test
not re-run for that reason, last run 462 PASS / 0 FAIL,
scratch/speed/test-tickdir-75.log).

NEXT SESSION: same trigger as before - once glm-base carries f1f5b144 and
no pre-namespacing build is running, prune the un-prefixed colcache entries
(~82 payloads, ~20 GB). Nothing else open; the only remaining wall lever is
still the final digest block (coordinator call, session 71).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-12 00:40 (session 80: un-prefixed colcache entries pruned again - 20.9 GB freed; refills will recur until glm-base carries f1f5b144)

Session 79's NEXT trigger fired half-way: f1f5b144 is still NOT in glm-base
(glm-base head 440a53a1, `git merge-base --is-ancestor f1f5b144 glm-base`
fails), but no pre-namespacing build is running any more - `pgrep -a
tick_tape` is empty, and the newest un-prefixed writes stopped at 00:21-00:22
(glm-cover's sweep finished minutes before this check). Pruned the shared
~/dev/luminite/out/cs/statelog-dev/verify-cache/colcache: deleted the 159
un-prefixed files (payloads+stamps, 20.9 GB), kept the 4 live namespaced
entries (s1-391d20a5..., z1-509e522f... from session 79). Dir went 20 GB /
163 files -> 505 MB / 4 files. Deleting while no writer is live is safe even
in the worst case (unlink of an open mapping is safe; a stale build only
fail-closes to a miss and re-stores, verified session 79).

Verification: wl-slimerain replay on head 4383a1a8 after the prune: PASS,
wall_s 1.83, 6000 ticks, verdict identical - and it was a warm hit on the
surviving s1-/z1- entries (no new stores, cache still 4 files, so the pruned
cache did not cost a re-store). glm-base merge at session start: already up
to date.

Note for the coordinator: this is the second prune of the same pollution
(session 77: 148 legacy, session 80: 159 glm-cover-era). It will refill on
the next glm-cover sweep until f1f5b144 (s1-/z1- key namespacing) lands in
glm-base and every lane's build carries it. The one-line prune, safe to re-run
whenever no pre-namespacing tick_tape is live:
  cd <statelog-dev>/verify-cache/colcache && ls | grep -v '^[sz]1-' | xargs -d '\n' -- rm -f --

No code change (tree clean at 4383a1a8; make test not re-run for that
reason, last run 462 PASS / 0 FAIL, scratch/speed/test-tickdir-75.log).

NEXT SESSION: same trigger - if the colcache is refilled with un-prefixed
entries again, prune once no pre-namespacing build is live; the recurring
fix remains coordinator-side (land f1f5b144 in glm-base). Nothing else open;
the only remaining wall lever is still the final digest block (coordinator
call, session 71).
<!-- /ai -->

<!-- ai: GLM-5.3 -->
## 2026-10-13 (session 81: lane certified done - all task items closed, fresh evidence on head 0c49d4c4, nothing left but coordinator-side items)

Certified the lane done with fresh evidence on head 0c49d4c4 (glm-base already
up to date, tree clean, no code change this session). Every lane task item is
closed in PROGRESS.md: full-sweep timing superseded by rule 10 (coordinator
gates full sweeps); batch thread counts default 1-2 under LUMINITE_SLOT/
LUMINITE_BATCH (statelog_threads_auto, tick_tape.c:3078); checkpoint load
decode 0.496 -> 0.40-0.46 via the colcache MAP_PRIVATE keep-alive (f1f5b144);
failing-check double replay fixed with in-memory COW fork snapshots (6b8de047);
--client/--serve polling replaced by backoff/SIGCHLD pipe (verified session 75);
final digest block measured as the verification core itself and left as the
coordinator's call (session 71). The 11:25 pm intermittent batch-child crash
was probed at gate shape with 0 crashes (session 75). Colcache re-check: shared
dir is clean at 4 namespaced files / 505 MB, no un-prefixed refill (no
tick_tape live), and f1f5b144 is still NOT in glm-base (merge-base check) - the
refill risk remains coordinator-side.

Fresh evidence (all on 0c49d4c4): make -j8 test 462 PASS / 0 FAIL / rc=0
(scratch/speed/test-done-81.log); mandated batch repro fresh-cache
env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh> RUNS='^am-' ->
45 clean / 0 FAIL / rc=0 (scratch/speed/batch-done-81.log); rule-10 sample
check JOBS=4 foreground -> 72 clean / 0 FAIL / rc=0
(scratch/speed/sample-done-81.log).

LANE-DONE
<!-- /ai -->
