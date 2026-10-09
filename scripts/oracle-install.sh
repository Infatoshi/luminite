#!/usr/bin/env bash
# oracle-install.sh NNNN BUILD_BIN PATCH: install a built candidate oracle
# (strip patch NNNN) without swapping the binary under a running recording.
#
# 2026-10-08: the 0096 swap (mv net8.0 aside, cp the new build in) landed
# inside the hv-shoot-486 recording (17:26:54-17:27:48). tModLoader loads
# assemblies lazily from its base path, so that recording mixed builds and
# its final digest matched neither binary.
#
# The recording scripts in out/cs/statelog-dev (run.sh, scen/mk.sh, pf-mk.sh,
# pf-mk-ded.sh, pf-run-ded.sh, restep.sh, wmk.sh) hold a shared flock on
# out/cs/statelog-dev/oracle-bin.lock while dotnet runs. This takes it
# exclusively (waiting for running recordings to finish; new ones queue),
# also waits until no other process has its working directory in the live
# bin, then: patch -p1 the live tree, net8.0 -> net8.0.preNNNN,
# copy BUILD_BIN in, copy PATCH to cs/strip. Run oracle-determinism.sh with
# ORACLE_BIN=BUILD_BIN first and list the patch in sim-neutral-patches.txt
# if it is sim-neutral. Copy the patch to the Mac's cs/strip yourself.
set -euo pipefail
N=${1:?usage: oracle-install.sh NNNN BUILD_BIN PATCH}
NEW=$(cd "${2:?build bin dir}" && pwd)
P=$(realpath "${3:?patch}")
R=/home/infatoshi/dev/luminite
TML=$R/cs/tModLoader
B=$TML/src/tModLoader/Terraria/bin/Release
LOCK=$R/out/cs/statelog-dev/oracle-bin.lock
[ -d "$B/net8.0" ] && [ ! -e "$B/net8.0.pre$N" ] || { echo "bad state: $B/net8.0.pre$N exists or net8.0 missing" >&2; exit 2; }
(cd "$TML" && patch --dry-run -p1 < "$P" > /dev/null) || { echo "patch does not apply" >&2; exit 2; }
exec 9>"$LOCK"
echo "waiting for running recordings (exclusive $LOCK)..."
flock -x 9
while :; do
	busy=0
	for p in /proc/[0-9]*; do
		c=$(readlink "$p/cwd" 2>/dev/null || true)
		case "$c" in "$B/net8.0"|"$B/net8.0/"*) busy=1; break;; esac
	done
	[ "$busy" = 0 ] && break
	echo "a process still runs in $B/net8.0; waiting"; sleep 10
done
(cd "$TML" && patch -p1 < "$P")
mv "$B/net8.0" "$B/net8.0.pre$N"
cp -a "$NEW" "$B/net8.0"
cp "$P" "$R/cs/strip/"
echo "installed $N: $(sha256sum "$B/net8.0/tModLoader.dll" | cut -c1-12)"
