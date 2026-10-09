#!/usr/bin/env bash
# oracle-determinism.sh [N] [RUN...]: re-record N (default 5) small cached
# oracle runs on the live oracle and check the new recordings are identical
# to the cached ones, to catch oracle drift (a strip patch, a dotnet or tML
# update, a nondeterministic harness change) early. Run it weekly on Tetra.
#
# Candidates: runs under out/cs/statelog-dev/runs recorded after the newest
# strip patch was installed (an older recording may differ for a good
# reason), with a state log and at most 2,600 ticks; the N with the fewest
# ticks, or the named RUNs. Each is recorded from its own run.conf, its state
# log redirected to a scratch dir, through slot.sh.
#
# Identical means: every tape.json record (tick, RNG draws, RNG state; the
# digest-bearing records through the final checkpoint's section digests,
# identity excluded since it names the binary), the decompressed state.zst
# and events.zst byte for byte, and rng.zst columns 1-6 (the site labels move
# with JIT tiering). Output: OUT (default out/oracle-determinism/<date>), one
# line per run and a summary. Exit 1 if any run differs. COMPARE_ONLY=<dir>
# re-checks an earlier recording dir without recording. ORACLE_BIN=<dir>
# records with another build (a candidate strip patch before its install).
set -u
D=/home/infatoshi/dev/luminite/out/cs/statelog-dev
BIN=${ORACLE_BIN:-/home/infatoshi/dev/luminite/cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0}
STRIP=/home/infatoshi/dev/luminite/cs/strip
SLOT=${SLOT:-$D/slot.sh}
N=5
if [ $# -gt 0 ] && [[ "$1" =~ ^[0-9]+$ ]]; then N=$1; shift; fi
OUT=${COMPARE_ONLY:-${OUT:-/home/infatoshi/dev/luminite/out/oracle-determinism/$(date +%Y%m%d-%H%M%S)}}
mkdir -p "$OUT"
export PATH=/data/gamer-home-20260916/dotnet:$PATH DOTNET_ROOT=/data/gamer-home-20260916/dotnet

# The newest patch that changes simulation (scripts/sim-neutral-patches.txt).
NEUTRAL=$(grep -Eo '^[0-9]{4}' "$(dirname "$0")/sim-neutral-patches.txt" 2>/dev/null | tr '\n' ' ')
newest=$(for p in "$STRIP"/[0-9][0-9][0-9][0-9]-*.patch; do
	n=$(basename "$p"); n=${n%%-*}
	case " $NEUTRAL " in *" $n "*) continue;; esac
	stat -c %Y "$p"
done | sort -n | tail -1)
if [ -n "${COMPARE_ONLY:-}" ]; then
	:
elif [ $# -gt 0 ]; then
	printf '%s\n' "$@" > "$OUT/picked.txt"
else
	for d in "$D"/runs/*/; do
		r=$(basename "$d")
		[ -f "$d/c.conf" ] && [ -f "$d/statelog/state.zst" ] && [ -f "$d/run.conf" ] || continue
		[ "$(stat -c %Y "$d/run.conf")" -ge "$newest" ] || continue
		t=$(sed -n 's/^ticks = //p' "$d/run.conf")
		[ -n "$t" ] && [ "$t" -le 2600 ] && echo "$t $r"
	done | sort -n | head -"$N" | cut -d' ' -f2 > "$OUT/picked.txt"
fi
[ -s "$OUT/picked.txt" ] || { echo "no run recorded on the current strip level" | tee "$OUT/summary.txt"; exit 2; }

record() {
	local r=$1 S=$OUT/$1
	mkdir -p "$S/tmp"
	sed "s#^statelog = .*#statelog = $S/statelog#" "$D/runs/$r/run.conf" > "$S/run.conf"
	(cd "$BIN" && TMPDIR=$S/tmp MONOMOD_HelperDropPath=$S/tmp "$SLOT" dotnet tModLoader.dll \
		--luminite-tick tape --conf "$S/run.conf" --output "$S/tape") > "$S/oracle.log" 2>&1
	echo "$r rc=$?"
}
export -f record
export OUT D BIN SLOT
[ -n "${COMPARE_ONLY:-}" ] || xargs -P 5 -I{} bash -c 'record "$1"' _ {} < "$OUT/picked.txt" > "$OUT/record.txt"

uv run -q --no-project --with zstandard python - "$D/runs" "$OUT" "$OUT/picked.txt" > "$OUT/results.txt" <<'PY'
import json, sys, zstandard
runs, out, picked = sys.argv[1], sys.argv[2], sys.argv[3]
def unz(p):
    with open(p, "rb") as f:
        return zstandard.ZstdDecompressor().stream_reader(f).read()
def cols6(p):
    return b"\n".join(b"\t".join(l.split(b"\t")[:6]) for l in unz(p).split(b"\n"))
for name in open(picked).read().split():
    a, b = f"{runs}/{name}", f"{out}/{name}"
    bad = []
    try:
        ta, tb = json.load(open(a + "/tape/tape.json")), json.load(open(b + "/tape/tape.json"))
        ra, rb = ta["records"], tb["records"]
        if len(ra) != len(rb):
            bad.append(f"records {len(ra)} vs {len(rb)}")
        for x, y in zip(ra, rb):
            k = next((k for k in ("tick", "rand_draws", "rand_state") if x[k] != y[k]), None)
            if k:
                bad.append(f"tick {x['tick']} {k} {x[k]} vs {y[k]}")
                break
        ma = json.load(open(a + "/tape/final/manifest.json"))["digests"]
        mb = json.load(open(b + "/tape/final/manifest.json"))["digests"]
        sec = [k for k in ma if k not in ("root", "identity") and ma.get(k) != mb.get(k)]
        if sec:
            bad.append("final sections " + ",".join(sec))
        for f in ("state.zst", "events.zst"):
            if unz(f"{a}/statelog/{f}") != unz(f"{b}/statelog/{f}"):
                bad.append(f + " differs")
        try:
            if cols6(a + "/statelog/rng.zst") != cols6(b + "/statelog/rng.zst"):
                bad.append("rng.zst values differ")
        except FileNotFoundError:
            pass
    except Exception as e:
        bad.append(f"{type(e).__name__}: {e}")
    print(("SAME " if not bad else "DIFF ") + name + ("" if not bad else ": " + "; ".join(bad)))
PY
{
	echo "oracle-determinism $(date '+%F %H:%M'): $(grep -c '^SAME' "$OUT/results.txt") same, $(grep -c '^DIFF' "$OUT/results.txt") different (binary $(sha256sum "$BIN/tModLoader.dll" | cut -c1-12), newest patch $(ls "$STRIP"/[0-9][0-9][0-9][0-9]-*.patch | tail -1 | xargs basename | cut -c1-4))"
	cat "$OUT/results.txt"
} | tee "$OUT/summary.txt"
grep -q '^DIFF' "$OUT/results.txt" && exit 1
exit 0
