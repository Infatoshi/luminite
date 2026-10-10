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
#                                     divergence (state fields and RNG calls)
#   scripts/lane.sh runs              list cached oracle runs
#   scripts/lane.sh test NAME         sync, then make test on Tetra (about 30 s)
#
# Oracle runs live in Tetra out/cs/statelog-dev/runs (make one with oracle.sh
# there). See AGENTS.md "State log" and "Divergence lanes".
set -euo pipefail
LANES_MAC="$HOME/dev/luminite-lanes"
LANES_TETRA="/home/infatoshi/dev/luminite-lanes"
REPO_TETRA="/home/infatoshi/dev/luminite"
DEV="$REPO_TETRA/out/cs/statelog-dev"
cmd=${1:?usage: lane.sh new|sync|check|runs|test}
shift

sync_lane() {
	local name=$1
	local src="$LANES_MAC/$name"
	[ -d "$src" ] || { echo "no lane $src" >&2; exit 2; }
	# One rsync, one ssh connection. Each extra connection costs a session on
	# the shared ControlMaster (MaxSessions 10); past that ssh opens a fresh
	# connection, which Tetra's sshd PerSourcePenalties can refuse for up to
	# 600 s. -R keeps the paths after each /./ (it creates docs/ and cs/).
	# --delete keeps Tetra in step when a tracked file is removed (a stale
	# source would still be compiled). Tetra's build output lives in out/;
	# __pycache__ and verify/parity/.venv are made on Tetra and stay there.
	local meta srcs
	meta=$(mktemp -d)
	# What was synced, for run-sweep.sh's header (the Tetra twin's git HEAD
	# does not move with rsync).
	{ git -C "$src" rev-parse --short HEAD
	  git -C "$src" status --porcelain --untracked-files=no -- hellstone scripts verify | grep -q . && echo " +uncommitted" || true
	} | tr -d '\n' > "$meta/.synced-commit"
	srcs=("$src/./hellstone" "$src/./scripts" "$src/./verify" "$meta/./.synced-commit")
	# coverage-map.py reads docs/subsystems.tsv (subsystem anchors).
	[ -f "$src/docs/subsystems.tsv" ] && srcs+=("$src/./docs/subsystems.tsv")
	# The real-client harness sources (scripts/client-sweep.sh runs them).
	[ -d "$src/cs/client-mod" ] && srcs+=("$src/./cs/client-mod")
	rsync -aR --delete --exclude out --exclude .git --exclude '*.o' --exclude __pycache__ --exclude .venv \
		"${srcs[@]}" "tetra:$LANES_TETRA/$name/" || { rm -rf "$meta"; return 1; }
	rm -rf "$meta"
}

case "$cmd" in
new)
	name=${1:?name}
	base=${2:-statelog}
	mkdir -p "$LANES_MAC"
	git -C "$(dirname "$0")/.." worktree add -q "$LANES_MAC/$name" -b "lane/$name" "$base"
	ssh tetra "mkdir -p $LANES_TETRA && git -C $REPO_TETRA worktree add -q $LANES_TETRA/$name -b lane/$name $base"
	echo "lane $name: mac $LANES_MAC/$name, tetra $LANES_TETRA/$name"
	;;
sync)
	sync_lane "${1:?name}"
	;;
check)
	name=${1:?name}
	run=${2:?run}
	sync_lane "$name"
	ssh tetra "KEYS=${KEYS:-25} LIMIT=${LIMIT:-60} LINES_MAX=${LINES_MAX:-80} $DEV/check.sh $LANES_TETRA/$name $run ${3:-}"
	;;
runs)
	ssh tetra "cd $DEV/runs && for r in */; do r=\${r%/}; t=\$(grep -o '\"ticks_run\": [0-9]*' \$r/statelog/statelog.json 2>/dev/null | grep -o '[0-9]*'); m=\$(sed -n 's/^player_update = //p' \$r/run.conf); [ -f \$r/c.conf ] && echo \"\$r mode=\${m:-abort} ticks=\${t:-running}\"; done"
	;;
test)
	name=${1:?name}
	sync_lane "$name"
	# TEST_CACHE skips unit-test cases whose binary and input files match
	# their last PASS (tests/run_tests_parallel.sh). The integrator gate
	# runs make test without it. A recorded case runs under strace (about 6x
	# a short tick test), so the ~300 tick cases an edit invalidates get 16
	# jobs instead of the default 6.
	ssh tetra "cd $LANES_TETRA/$name && TEST_CACHE=$LANES_TETRA/$name/out/hellstone/test-cache TEST_JOBS=16 make -j32 test > ../out-test-$name.log 2>&1; rc=\$?; grep -E '^FAIL|FAIL ' ../out-test-$name.log | head; tail -1 ../out-test-$name.log; echo make-test rc=\$rc"
	;;
*)
	echo "unknown command $cmd" >&2
	exit 2
	;;
esac
