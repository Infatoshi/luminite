# Rules for every luminite GLM lane (Anvil)

You are porting Terraria (tModLoader 1.4.4.9) to C, in hellstone/, so the C
port ("the port", built as out/hellstone/tick_tape) reproduces the oracle
recordings exactly. You work on Anvil only, in your own git worktree, on your
own branch. A coordinator merges your branch; you never push or merge.

Hard rules:
1. Never run the oracle (dotnet, tModLoader) or the real client. Never ssh to
   tetra except to copy one state log for a failing run:
   rsync tetra-direct:dev/luminite/out/cs/statelog-dev/runs/RUN/statelog/ DEST/
   (never run anything there). No new recordings exist; verification uses the
   recordings already under out/cs/statelog-dev/runs.
2. Every command finishes in seconds. Anything longer (a sweep) runs in the
   background with output to a file, and you keep working meanwhile. Never
   block in a sleep or wait loop. Use at most 16 parallel jobs.
3. Port only from the C# reference at
   ~/dev/luminite/cs/tModLoader/src/tModLoader/Terraria/ (read only). Cite the
   C# file and lines in a comment beside every ported branch. Keep the port's
   style. Anything not ported must fail closed (return the UNIMPLEMENTED error
   with the C# site), never guess.
4. Never re-record, never edit a recording, never weaken a check to make a run
   pass. A mismatch is a bug to fix or to report.
5. Kill only processes you started (by PID). Never touch other lanes' trees.
6. Before you say a change is done: `make -j16 test` in your worktree passes,
   and the fixtures your change affects replay PASS:
   scripts/tape-replay.sh $PWD RUNNAME   (one run, about a second)
   or a background sweep: JOBS=16 scripts/run-sweep.sh --changed $PWD > /tmp/glm-LANE-sweep.log 2>&1 &
7. Port-only probes (no oracle) are allowed for code no recording reaches:
   tick_tape probe keys (probe=1, probe.npc, probe.item, probe.inv, ...; see
   hellstone/tests/tick_tape.c set_key). Such code is listed in DEVLOG.md as
   "no oracle evidence" with the probe that runs it.
8. DEVLOG.md edits: wrap every passage you write in <!-- ai: GLM-5.3 --> and
   <!-- /ai --> lines, append only, keep it short.
9. Commit small, with a clear message ending:
   Co-Authored-By: GLM-5.3-Flash <noreply@z.ai>
10. Anvil has 32 cores shared with other projects. Your budget is JOBS=4 and
    make -j8. Never run a full 2,102-run sweep (plain or --changed): the
    coordinator gates every merge with one. Before you commit a change to
    shared code, run the pre-commit check in the FOREGROUND, no lock, no
    background-and-sleep:
      timeout 600 env JOBS=4 RUNS="$(cat ~/luminite-anvil/glm/sample-runs.re)" scripts/run-sweep.sh $PWD
    plus scripts/tape-replay.sh $PWD RUN for every recording your change can
    touch. It must show 0 FAIL and no new UNIMPLEMENTED; a change that breaks
    a recording is reverted. Never `sleep` more than 60 s and never poll a
    job you could run in the foreground. Only a job you expect to take over
    2 minutes (long replays, probe batches over 200 sessions) goes under
    flock /tmp/glm-sweep.lock; while it runs, work on the next stop instead
    of waiting, and read its log once at the start of your next step.
11. At the start of each round, merge the shared base into your branch:
    git merge --no-edit glm-base   (the coordinator updates the local branch
    glm-base after every merge; never fetch or reset branches named statelog). Before porting a C# method, check that no
    other lane already did: git log --all --oneline -S"MethodName" | head.
    The npc and fuzz lanes both ported Item.PickAnItemSlotToSpawnItemOn;
    the npc version was kept.
12. When you port a type that a unit test lists as closed (for example
    check(!tr_projectile_new_supported_type(N), ...) in hellstone/tests),
    flip that check in the same commit. make test must pass on your branch
    before you write progress; a red make test blocks the merge.
13. /tmp on Anvil is RAM (tmpfs). Never write scratch there: on 2026-10-11 the lanes' /tmp/glm-* dirs reached
    31 GB and the box ran out of memory, killing every process of the user. Put all scratch (probe outputs,
    state logs, raw dumps, batch dirs, logs) under ~/luminite-anvil/scratch/<lane>/ and delete what you no
    longer need at the end of each step. Your lane runs in a 12 GB memory scope; a job that needs more is wrong.
