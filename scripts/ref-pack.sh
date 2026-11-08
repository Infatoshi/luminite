#!/usr/bin/env bash
# ref-pack.sh OUT [RUN...]: one-time export of the oracle reference set for a
# port-only host. For each run in statelog-dev/runs (default all): run.conf,
# c.conf and tape/ copied as is, and its input scenario packed with each
# sections/*.bin as *.bin.zst (the checkpoint loader reads PATH.zst when PATH
# is missing). Paths keep the statelog-dev layout, so tape.json inputs resolve
# unchanged once OUT is placed at out/cs on the target. State logs are left
# out (about 32 MB a run); fetch one only for a failing run.
set -euo pipefail
D=${LUMINITE_ROOT:-$HOME/dev/luminite}/out/cs/statelog-dev
OUT=${1:?usage: ref-pack.sh OUT [RUN...]}; shift
mkdir -p "$OUT/statelog-dev/runs" "$OUT/tick/statelog-scen"
pack_one() {
	r=$1 OUT=$2 D=$3
	src=$(sed -n 's#^input = ##p' "$D/runs/$r/run.conf")
	[ -n "$src" ] || src=$(grep -o '"input":"[^"]*"' "$D/runs/$r/tape/tape.json" | head -1 | cut -d'"' -f4)
	mkdir -p "$OUT/statelog-dev/runs/$r"
	cp -p "$D/runs/$r/run.conf" "$D/runs/$r/c.conf" "$OUT/statelog-dev/runs/$r/" 2>/dev/null || true
	cp -rp "$D/runs/$r/tape" "$OUT/statelog-dev/runs/$r/"
	case $src in */statelog-dev/scen/*/scenario) name=${src#*/statelog-dev/scen/}; name=${name%/scenario} ;; *) echo "skip-input $r $src"; return 0 ;; esac
	real=$(readlink -f "$src")
	dst="$OUT/tick/statelog-scen/$name/scenario"
	[ -f "$dst/manifest.json" ] && return 0
	mkdir -p "$dst/sections"
	cp -p "$real/manifest.json" "$dst/"
	for f in "$real"/sections/*; do
		b=$(basename "$f")
		case $b in *.bin) zstd -6 --long=27 -T1 -q "$f" -o "$dst/sections/$b.zst" ;; *) cp -p "$f" "$dst/sections/" ;; esac
	done
}
export -f pack_one
if [ $# -gt 0 ]; then printf '%s\n' "$@"; else ls "$D/runs"; fi \
	| xargs -P "${JOBS:-8}" -I{} bash -c 'pack_one "$1" "$2" "$3"' _ {} "$OUT" "$D"
