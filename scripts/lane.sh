#!/usr/bin/env bash
# Divergence lanes: edit on the Mac, build and replay on Tetra.
#
#   scripts/lane.sh new NAME [BASE]   Mac worktree ~/dev/luminite-lanes/NAME and
#                                     Tetra worktree, branch lane/NAME from BASE
#                                     (default statelog; BASE must be on Tetra)
#   scripts/lane.sh sync NAME         copy tracked edits (hellstone/ scripts/ verify/)
#                                     from the Mac worktree to Tetra
#   scripts/lane.sh check NAME RUN [MAXTICKS]
#                                     sync, build tick_tape on Tetra, replay the
#                                     cached oracle run RUN, print the first
#                                     divergence (state fields and RNG calls);
#                                     a run that replays clean stops there
#                                     (FULL=1 logs and diffs it anyway)
#   scripts/lane.sh runs              list cached oracle runs
#   scripts/lane.sh test NAME         sync, then make test on Tetra (about 30 s)
#
# Oracle runs live in Tetra out/cs/statelog-dev/runs (make one with oracle.sh
# there). See AGENTS.md "State log" and "Divergence lanes".
# LANE_HOST=anvil runs sync, check and test on Anvil instead (same paths;
# Anvil holds a 1-in-8 sample of the runs, so a run outside it is missing).
set -euo pipefail
H=${LANE_HOST:-tetra}
LANES_MAC="$HOME/dev/luminite-lanes"
LANES_TETRA="/home/infatoshi/dev/luminite-lanes"
REPO_TETRA="/home/infatoshi/dev/luminite"
DEV="$REPO_TETRA/out/cs/statelog-dev"
cmd=${1:?usage: lane.sh new|sync|check|runs|test}
shift

# ssh and rsync to Tetra exit 255 when the shared connection is saturated
# (more than MaxSessions lanes on the mux, then sshd's per-source penalty
# refuses a fresh connection). Retry those; any other status is the
# command's own.
retry() {
	local i rc
	for i in 1 2 3 4 5 6 7 8 9 10; do
		"$@" && rc=0 || rc=$?
		[ $rc -ne 255 ] && return $rc
		sleep 1
	done
	return $rc
}

sync_lane() {
	local name=$1
	local src="$LANES_MAC/$name"
	[ -d "$src" ] || { echo "no lane $src" >&2; exit 2; }
	# One rsync (one round trip, about 0.5 s; six took about 2 s): the
	# tracked sources, docs/subsystems.tsv (coverage-map.py's subsystem
	# anchors), the real-client harness (scripts/client-sweep.sh runs it) and
	# .synced-commit, what was synced, for run-sweep.sh's header (the Tetra
	# twin's git HEAD does not move with rsync). --delete keeps Tetra in step
	# when a tracked file is removed (a stale source would still be
	# compiled); Tetra's build output lives in out/. "/./" starts each
	# source's path on Tetra (rsync -R).
	local tmp rc srcs=("$src/./hellstone" "$src/./scripts" "$src/./verify")
	[ -f "$src/docs/subsystems.tsv" ] && srcs+=("$src/./docs/subsystems.tsv")
	[ -d "$src/cs/client-mod" ] && srcs+=("$src/./cs/client-mod")
	# The arena code and the root Makefile, for `make arena-host` (the gate's
	# CPU-only arena build against this tree's hellstone).
	[ -d "$src/stardust" ] && srcs+=("$src/./stardust")
	[ -f "$src/Makefile" ] && srcs+=("$src/./Makefile")
	tmp=$(mktemp -d)
	{ git -C "$src" rev-parse --short HEAD
	  git -C "$src" status --porcelain --untracked-files=no -- hellstone scripts verify | grep -q . && echo " +uncommitted" || true
	} | tr -d '\n' > "$tmp/.synced-commit"
	srcs+=("$tmp/./.synced-commit")
	# --no-times --checksum: a changed file lands with Tetra's current mtime, so
	# make rebuilds it even when a Tetra build ran after the Mac edit (with
	# -a's preserved Mac mtime the source looked older than its object and
	# make kept the stale binary). Unchanged files are skipped by checksum.
	retry rsync -aR --no-times --checksum --delete --exclude out --exclude .git --exclude '*.o' --exclude __pycache__ --exclude .venv \
		"${srcs[@]}" "$H:$LANES_TETRA/$name/" && rc=0 || rc=$?
	rm -rf "$tmp"
	return $rc
}

case "$cmd" in
new)
	name=${1:?name}
	base=${2:-statelog}
	mkdir -p "$LANES_MAC"
	git -C "$(dirname "$0")/.." worktree add -q "$LANES_MAC/$name" -b "lane/$name" "$base"
	ssh $H "mkdir -p $LANES_TETRA && git -C $REPO_TETRA worktree add -q $LANES_TETRA/$name -b lane/$name $base"
	echo "lane $name: mac $LANES_MAC/$name, tetra $LANES_TETRA/$name"
	;;
sync)
	sync_lane "${1:?name}"
	;;
check)
	name=${1:?name}
	run=${2:?run}
	sync_lane "$name"
	# The worktree's scripts/lane-check.sh (two passes: the replay without
	# the state log first, which ends the check on PASS) when it has one.
	retry ssh $H "c=$LANES_TETRA/$name/scripts/lane-check.sh; [ -x \$c ] || c=$DEV/check.sh; FULL=${FULL:-} XSET=${XSET:-} KEYS=${KEYS:-25} LIMIT=${LIMIT:-60} LINES_MAX=${LINES_MAX:-80} \$c $LANES_TETRA/$name $run ${3:-}"
	;;
runs)
	ssh $H "cd $DEV/runs && for r in */; do r=\${r%/}; t=\$(grep -o '\"ticks_run\": [0-9]*' \$r/statelog/statelog.json 2>/dev/null | grep -o '[0-9]*'); m=\$(sed -n 's/^player_update = //p' \$r/run.conf); [ -f \$r/c.conf ] && echo \"\$r mode=\${m:-abort} ticks=\${t:-running}\"; done"
	;;
test)
	name=${1:?name}
	sync_lane "$name"
	# TEST_CACHE skips unit-test cases whose binary and input files match
	# their last PASS (tests/run_tests_parallel.sh). The integrator gate
	# runs make test without it. A recorded case runs under strace (about 6x
	# a short tick test), so the ~300 tick cases an edit invalidates get 16
	# jobs instead of the default 6.
	ssh $H "cd $LANES_TETRA/$name && TEST_CACHE=$LANES_TETRA/$name/out/hellstone/test-cache TEST_JOBS=16 make -j32 test > ../out-test-$name.log 2>&1; rc=\$?; grep -E '^FAIL|FAIL ' ../out-test-$name.log | head; tail -1 ../out-test-$name.log; echo make-test rc=\$rc"
	;;
*)
	echo "unknown command $cmd" >&2
	exit 2
	;;
esac
