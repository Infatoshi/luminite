#!/usr/bin/env bash
# oracle-install.sh: build and install the oracle (tModLoader) only from the
# live source, so the installed binary always matches cs/strip.
#
#   oracle-install.sh build NNNN PATCH   candidate: copy the live source
#       (cs/tModLoader minus bin/obj) to out/oracle-cand-NNNN, apply PATCH
#       there, build, check every cs/strip patch is in that source, and
#       record the source hash. Prints the candidate bin for
#       ORACLE_BIN=... scripts/oracle-determinism.sh.
#   oracle-install.sh build rebuild -    the same without a patch (rebuild
#       the live source as it stands).
#   oracle-install.sh install NNNN PATCH (or: install rebuild -)
#       under the exclusive oracle lock: apply PATCH to the live source,
#       hash the live source and refuse unless it equals the candidate's
#       (the live source moved since the build: build again), wait for any
#       process running in the live bin, move net8.0 aside to
#       net8.0.preNNNN, copy the candidate bin in, copy PATCH to cs/strip.
#       Before the lock, the candidate must re-record a fixed set of runs
#       identically (oracle-determinism.sh; FORCE=1 skips, for a patch
#       that is meant to change simulation).
#
# 2026-10-08: the 0096 swap landed inside a running recording (the lock).
# 2026-10-09: 0099/0100 candidates were built from copies of the source
# made before 0098 was installed, so the live binary lost 0098 (the source
# hash check). The recording scripts in out/cs/statelog-dev hold
# oracle-bin.lock shared while dotnet runs.
#
# Patch check: in a scratch copy of the candidate source, every cs/strip
# patch is reversed newest first; each must reverse cleanly, except the
# numbers in OLD_IRREVERSIBLE (applied before the reversible history:
# they no longer reverse against the current source).
set -euo pipefail
MODE=${1:?usage: oracle-install.sh build|install NNNN|rebuild PATCH|-}
N=${2:?NNNN or rebuild}
P=${3:?patch path or -}
R=/home/infatoshi/dev/luminite
TML=$R/cs/tModLoader
STRIP=$R/cs/strip
B=$TML/src/tModLoader/Terraria/bin/Release
LOCK=$R/out/cs/statelog-dev/oracle-bin.lock
CAND=$R/out/oracle-cand-$N
OLD_IRREVERSIBLE=" 0011 0012 0014 0017 0023 0027 0028 0033 0034 0035 0036 0037 0038 0039 0041 "
export PATH=/home/infatoshi/.dotnet8:$PATH DOTNET_ROOT=/home/infatoshi/.dotnet8
[ "$P" = - ] || P=$(realpath "$P")

src_hash() {
	# Build output lives in bin/, obj/ and obj_* (FNA/obj_core): not source.
	(cd "$1" && find . -type f -not -path '*/bin/*' -not -path '*/obj/*' -not -path '*/obj_*/*' \
		-not -path '*/tModLoader-Logs/*' -print0 | LC_ALL=C sort -z \
		| xargs -0 sha256sum | sha256sum | cut -c1-64)
}

check_patches() {
	local src=$1 first=${2:-} tmp p n bad=0
	tmp=$(mktemp -d "$R/out/oracle-revchk.XXXXXX")
	rsync -a --exclude bin --exclude obj "$src/" "$tmp/"
	# The candidate's own patch is the newest: reverse it first.
	if [ -n "$first" ] && ! (cd "$tmp" && patch -R -p1 -s < "$first" > /dev/null 2>&1); then
		echo "MISSING $(basename "$first") (the candidate patch)"
		bad=1
	fi
	for p in $(ls "$STRIP"/*.patch | sort -r); do
		n=$(basename "$p" | cut -c1-4)
		if (cd "$tmp" && patch -R -p1 -s --dry-run < "$p" > /dev/null 2>&1); then
			(cd "$tmp" && patch -R -p1 -s < "$p" > /dev/null)
		elif [ "${OLD_IRREVERSIBLE#* $n }" = "$OLD_IRREVERSIBLE" ]; then
			echo "MISSING $(basename "$p")"
			bad=1
		fi
	done
	rm -rf "$tmp"
	return $bad
}

case "$MODE" in
build)
	rm -rf "$CAND"
	mkdir -p "$CAND"
	rsync -a --exclude bin --exclude obj "$TML/" "$CAND/tModLoader/"
	if [ "$P" != - ]; then
		(cd "$CAND/tModLoader" && patch -p1 -s < "$P")
		cp "$P" "$CAND/"
	fi
	(cd "$CAND/tModLoader/src/tModLoader/Terraria" && dotnet build -c Release -nologo > "$CAND/build.log" 2>&1) \
		|| { echo "build failed: $CAND/build.log" >&2; exit 3; }
	first=""
	[ "$P" = - ] || first=$P
	check_patches "$CAND/tModLoader" "$first" || { echo "candidate source lacks installed patches" >&2; exit 4; }
	src_hash "$CAND/tModLoader" > "$CAND/source.sha256"
	echo "candidate $N: $CAND/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0"
	echo "  source $(cut -c1-12 "$CAND/source.sha256"), dll $(sha256sum "$CAND/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0/tModLoader.dll" | cut -c1-12)"
	;;
install)
	[ -f "$CAND/source.sha256" ] || { echo "no candidate $CAND: run build first" >&2; exit 2; }
	[ ! -e "$B/net8.0.pre$N" ] || { echo "$B/net8.0.pre$N exists" >&2; exit 2; }
	if [ "$P" != - ]; then
		cmp -s "$P" "$CAND/$(basename "$P")" || { echo "patch differs from the candidate's copy" >&2; exit 2; }
		(cd "$TML" && patch -p1 -s --dry-run < "$P" > /dev/null) || { echo "patch does not apply to the live source" >&2; exit 2; }
	fi
	# Sim-neutrality gate: the candidate re-records a fixed set of runs
	# (oracle-determinism.sh; DET_RUNS overrides) and every one must be
	# SAME. A patch meant to change simulation sets FORCE=1.
	if [ -z "${FORCE:-}" ]; then
		det=$R/out/oracle-determinism/install-$N-$(date +%Y%m%d-%H%M%S)
		ORACLE_BIN="$CAND/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0" OUT=$det \
			"$(dirname "$(realpath "$0")")/oracle-determinism.sh" 4 ${DET_RUNS:-wire-mech-a arena-walk-b rk-slime1 hv-paint-1071} \
			|| { echo "oracle-determinism found differences ($det); not installing (FORCE=1 for a sim change)" >&2; exit 6; }
		head -1 "$det/summary.txt" 2>/dev/null || true
	fi
	exec 9>"$LOCK"
	# Writer preference: recordings started through oracle-lock.sh wait while
	# this flag exists, so the install waits only for those already running.
	touch "$LOCK.pending"
	trap 'rm -f "$LOCK.pending"' EXIT
	echo "waiting for running recordings (exclusive $LOCK)..."
	flock -x 9
	while :; do
		busy=0
		for d in /proc/[0-9]*; do
			c=$(readlink "$d/cwd" 2>/dev/null || true)
			case "$c" in "$B/net8.0"|"$B/net8.0/"*) ;; *) continue;; esac
			# Only a running dotnet counts: a recording still waiting in
			# oracle-lock.sh for the pending flag (its shell, slot.sh,
			# time) has its cwd here too but runs nothing from net8.0 yet.
			[ "$(cat "$d/comm" 2>/dev/null)" = dotnet ] || continue
			busy=1; break
		done
		[ "$busy" = 0 ] && break
		echo "a process still runs in $B/net8.0; waiting"; sleep 10
	done
	[ "$P" = - ] || (cd "$TML" && patch -p1 -s < "$P")
	live=$(src_hash "$TML")
	if [ "$live" != "$(cat "$CAND/source.sha256")" ]; then
		[ "$P" = - ] || (cd "$TML" && patch -R -p1 -s < "$P")
		echo "the live source changed since candidate $N was built; build again" >&2
		exit 5
	fi
	mv "$B/net8.0" "$B/net8.0.pre$N"
	cp -a "$CAND/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0" "$B/net8.0"
	[ "$P" = - ] || cp "$P" "$STRIP/"
	echo "installed $N: dll $(sha256sum "$B/net8.0/tModLoader.dll" | cut -c1-12), source $(cut -c1-12 <<< "$live")"
	;;
*)
	echo "mode must be build or install" >&2; exit 2;;
esac
