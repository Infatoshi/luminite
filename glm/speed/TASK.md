Lane: speed (branch glm/speed, worktree ~/dev/luminite-lanes/glm-speed).

Goal: every per-fixture command under one second on Anvil, and a full replay
sweep of all 2,103 runs as fast as the 32 cores allow. Measure before and after
each change on Anvil and record both numbers in PROGRESS.md.
1. Time a full sweep: `JOBS=16 scripts/run-sweep.sh $PWD > /tmp/glm-speed-sweep.log 2>&1 &`,
   then report total wall time and the 20 slowest runs (secs column).
2. tick_tape spawns up to 16 threads for the final digest splice and state
   log; under a sweep that oversubscribes 32 cores. Make thread counts default
   to 1-2 when LUMINITE_SLOT or --batch is set (keep byte-identical output).
3. Remaining per-check costs, biggest first: checkpoint load decode (~0.7 s),
   final digest (~0.4-0.5 s: hash collections incrementally), a failing check
   replaying twice (keep fork snapshots in pass 1), and a 0.2 s polling step in
   the tick_tape --client/--serve loop (wait on the socket instead).
Every speed change must keep every verdict identical: run the full sweep
before and after and compare the result rows.

URGENT, before anything else (coordinator, 12:05 pm): the full Anvil gate on statelog 7d5fb733 has 20 regressions, all
in your checkpoint/tick_tape work. All 20 were clean at eeb1a5ef. Bisect: a753afda (pending player slots stay raw)
is the first bad commit for arena-walk-a.
  a) arena-walk-a, arena-walk-b, arena-pol-px-s1-50000/50001, arena-pol-vec-s3-50000/50001,
     wf0109-arena-pol-vec-s3-50001: FAIL tick=2400/4000 digest (first state diff: Main.dust[11].position at tick 2336).
     Still failing on your head 86bd10bc.
  b) pf-brk-doll, pf-brk-hatrack, pf-te-doll, pf-te-hatrack, wl-doll-ui: "Main.player[255] is not an object";
     fixed on your head by 9368899d (confirmed).
  c) v3-2day-172800, v3-cycle-86400, v3-full-day-54000, v3-week-604800, v3-week-604800-ck, wl-gen-day-48200,
     wl-hm-200k, wl-hm-30day-ck: whole replays PASS, but run-sweep's segment resume from a port snapshot fails:
     "resume: from tick 50000 (.../port-snap/<key>/v3-full-day-54000/tick-50000) FAIL tick=50001 phase-run rc=24
     Player.Update needs world tiles". Resumed snapshots must bind/decode what the raw-slot change skips.
Fix a) and c) at root (or revert a753afda and its follow-ups if you cannot), then show each of the 20 PASS with
scripts/tape-replay.sh, and for c) also through the segment path:
  RUNS="^(v3-full-day-54000|wl-gen-day-48200)$" scripts/run-sweep.sh $PWD   (under the lock)
Speed work that changes a verdict is a regression, never a win.
Rule 10 changed: no full or --changed sweeps; use the sample check. The coordinator killed your queued full sweep.

URGENT (coordinator, 5:00 pm): memory. The gate on a2d203ff (your memo commits 7b05537f, 8e151aa3, f8c656ed,
355d2157 included) ran 16 batch tick_tape servers at ~3.1 GB RssShmem each (memfd arena) and Anvil hit the
global OOM at 2:52 pm, which killed the user's systemd manager and every process on the box. A 9-run batch
peaks at ~1.05 GB per server. Measure the arena high-water per batch chunk on c518374c (before your memo
commits) vs your head, find what grows (memo clones kept per run? arena never reset between runs?), and
bound it: a batch server must not grow with the number of runs it serves. Also the kernel logged tick_tape
segfaults in libc memcpy at 14:51:51, in the batch servers, before the OOM; check the memcpy+rebase clone
path (355d2157) for reads past the arena. Report peak RssShmem per server before/after in PROGRESS.md.

URGENT, first (coordinator, 5:55 pm): the shared verify cache crashes other builds. run-sweep.sh defaults
TICK_VERIFY_CACHE to out/cs/statelog-dev/verify-cache, shared by every worktree and build (271k files). Gate
a2d203ff (before your chunk-stamp/memo commits landed there) segfaulted on all 2,102 runs ("child killed by
signal 11"); the same 9 runs are 9/9 clean with a fresh empty cache. A stamp written by one build must never
be read by another: key the cache directory by the stamp format and the tick_tape build (e.g. the
--snapshot-layout signature, as SNAPROOT already does), and make the reader fail closed (ignore or re-hash
a stamp it cannot validate), never crash. Show: an old-format stamp dir read by your build re-hashes cleanly.

URGENT (coordinator, 7:30 pm): bisect over c518374c..ed1ab4c0 names YOUR f8c656ed (store-side twin encode
memo) as the commit that makes every tick_tape --batch child segfault (signal 11, first child included);
direct replays pass, so tape-replay.sh alone never shows it. statelog reverted it (169a7804, now glm-base).
Repro in 3 minutes: env JOBS=1 TICK_SPLICE_SERIAL=1 TICK_VERIFY_CACHE=<fresh dir> RUNS='^am-'
scripts/run-sweep.sh $PWD  -> 45/45 clean without it, 0 clean with it. Merge glm-base, then fix the memo
under the batch fork server (or leave it out). From now on every speed change must pass that batch repro
before commit, in addition to the sample check.

Coordinator note (8:30 pm): your aux_load and wind TIMING prints were unconditional; run-sweep took "TIMING wind 0.000" as the verdict line and the ab8bac0d gate failed/staled six PASSing runs. statelog 908b734a gates them behind TICK_TAPE_TIMING; merge glm-base. Every diagnostic print must be behind an env var or flag.

Coordinator note (11:25 pm): intermittent batch-child crash. Gate 440a53a1: arena-night-rand-50014 and wl-biome-snow came back stale "rc=1 child killed by signal 11"; kernel: "tick_tape segfault at 0 ... in libc.so.6[1aa216]" at 22:24:32 and 22:32:55 (a NULL pointer into a libc string/memory routine). Both PASS directly and 2/2 through the batch path alone, so it depends on batch order or timing. Find it (ASan build of tick_tape --batch over the full gate list order in ~/dev/out-runsweep/luminite/batch/*.list, or a core dump) and fix it. Top priority after your current step.
