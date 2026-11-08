#!/usr/bin/env bash
# gap-probe-one.sh WORKTREE ID...: replay bulk gap probes (scripts/gap-probe.py
# gen output, ID like projectile-408 or npc-8) on WORKTREE's tick_tape and
# print the first fail-closed stop per ID, or "clean". PROBE (default
# ~/dev/luminite-lanes/bulk/probe) is the gen output directory. Runs on the 4-GPU box.
set -u
W=$(cd "${1:?usage: gap-probe-one.sh WORKTREE ID...}" && pwd); shift
P=${PROBE:-$HOME/dev/luminite-lanes/bulk/probe}
T=$W/out/hellstone/tick_tape
for id in "$@"; do
	args=$(grep -h -P "probes/$id/c.conf\t" "$P"/batch/*.list | head -1 | tr "\t" " ")
	if [ -z "$args" ]; then echo "$id: no probe"; continue; fi
	# shellcheck disable=SC2086
	out=$(cd /tmp && "$T" $args 2>&1 | grep -m1 -iE "unimplemented|error|FAIL")
	echo "$id: ${out:-clean}"
done
