#!/usr/bin/env bash
# accept-coverage.sh WORKTREE: add the accept fixtures (hellstone/tick/confs,
# tick_accept and tick_tape confs) to the coverage map's executed set.
#
# Builds --coverage tick_accept and tick_tape into out/hellstone-cov (the
# objects run-sweep.sh uses), runs every conf JOBS at a time, and for each
# one that PASSes (oracle-checked) writes the C functions it executed to
# runsweep-cache/<tree>/accept--<conf>.fns, which scripts/coverage-map.py
# reads with the tape runs. Failing confs add nothing. Summary on stdout.
set -u
W=$(cd "${1:?usage: accept-coverage.sh WORKTREE}" && pwd)
D=${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev
JOBS=${JOBS:-16}
CACHE=${CACHE:-$D/runsweep-cache/$(basename "$W")}
O=$(dirname "$W")/out-accept-cov/$(basename "$W")
rm -rf "$O"; mkdir -p "$O/cov" "$O/logs" "$CACHE"
rm -f "$CACHE"/accept--*.fns
SECONDS=0
COVFLAGS="-std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-unused-parameter -ffp-contract=off -Iinclude -Werror --coverage"
(cd "$W/hellstone" && make -j16 UV_PYTHON=true OUT=../out/hellstone-cov CFLAGS="$COVFLAGS" \
	../out/hellstone-cov/tick_accept ../out/hellstone-cov/tick_tape > "$O/build.log" 2>&1) \
	|| { echo "coverage build failed: $O/build.log" >&2; exit 3; }
export W O CACHE
one() {
	local c=$1 n tool
	n=$(printf '%s' "$c" | tr / _)
	if grep -Eq '^[[:space:]]*tape[[:space:]]*=' "$c"; then tool=tick_tape; else tool=tick_accept; fi
	GCOV_PREFIX="$O/cov/$n" "$W/out/hellstone-cov/$tool" --conf "$PWD/$c" > "$O/logs/$n.log" 2>&1
	if [ $? -eq 0 ] && grep -q '^PASS' "$O/logs/$n.log"; then
		python3 "$W/scripts/run_sweep_cache.py" fns "$O/cov/$n" "$W/out/hellstone-cov/obj-tick" \
			"$CACHE/accept--$n.fns" && echo "PASS $c"
	else
		echo "FAIL $c"
	fi
	rm -rf "$O/cov/$n"
}
export -f one
cd "$W/hellstone/tick/confs" || exit 2
find . -name '*.conf' | sed 's|^\./||' | sort | xargs -P "$JOBS" -I{} bash -c 'one "$1"' _ {} > "$O/results.txt"
echo "accept-coverage $(basename "$W"): $(grep -c '^PASS' "$O/results.txt") PASS, $(grep -c '^FAIL' "$O/results.txt") FAIL of $(wc -l < "$O/results.txt") confs in ${SECONDS}s"
