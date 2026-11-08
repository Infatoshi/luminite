#!/usr/bin/env bash
# client-sweep.sh [OUT]: replay a fixed set of full-mode fixtures on the real
# client (out/client-mod, llvmpipe) and compare each against its oracle
# recording in out/cs/statelog-dev/runs. Runs on the 4-GPU box.
#
# One row per fixture:
#   clean       RNG in-update draws agree, no state group outside the
#               presentation ignore list, light maps equal (records within
#               the cosmetic-stream light tolerance are counted, not failed)
#   DIFF        the first non-presentation difference (RNG, state or light)
#   incomplete  the client did not finish the recording's ticks
# A result is cached under OUT/cache by fixture, oracle binary hash, client
# mod binary hash, comparison tool hash and recording stamp (statelog.json
# and run.conf); a fixture re-runs only when one of those changes.
#
# Env: FIXTURES (space list, default below), JOBS concurrent clients
# (default 4), MIN_FREE_GB for slot.sh (default 24: a client takes 3-5 GB),
# FORCE=1 ignores the cache. ANALYZE_ONLY=1 (with FORCE=1) analyses a kept
# client run (runs/cs-FIXTURE, kept for every DIFF) again instead of launching.
#
# WARM=1: warm client. The fixtures to run go through run.sh --batch, BATCH
# (default 8) per client launch, instead of one launch each; analysis and
# rows are unchanged. Warm mode first passes a self-test, or the sweep runs
# cold: WARM_A (default v3-walk-256, has light maps) cold, then WARM_A,
# WARM_B (default fk-moonlord: skies, a boss, many projectiles), WARM_A in one warm launch; both warm runs of
# WARM_A must be the same run as the cold one (cs/client-mod/warmcmp.py:
# in-update RNG draws identical, no state group beyond wall-clock noise,
# light maps identical at S, P and B). The verdict is cached per client and
# tools hash. A fixture a batch did not finish re-runs cold.
set -u
L=${LUMINITE_ROOT:-$HOME/dev/luminite}
CM=${CLIENT_MOD_WORK:-$L/out/client-mod}          # client work dir: tml build, runs, logs
CMS=$(cd "$(dirname "$0")/../cs/client-mod" && pwd)  # client mod sources and tools
D=${FIXTURE_DIR:-$L/out/cs/statelog-dev}
OUT=${1:-$HOME/dev/luminite-lanes/out-client-sweep}
mkdir -p "$OUT/cache" "$OUT/rows"
FIXTURES=${FIXTURES:-"v3-walk-256 v3-full-day-54000 v3-cycle-86400 v3-biome-beach v3-biome-jungle finv-goblin-hm fk-prime-kill fk-qs-kill pf3-wings-fishron-400 pf3-hook-webslinger-300 hm-hallow-night ev-eclipse-1500 pf-mount-240 pf3-minecart-520 wire-mech-a fdd2-w5 fpm-w10 fk-moonlord fk-eol-kill wl-hm-200k hv-pet-5098 pf-dd2-sentry-3824 pf3-armor-molten-400 hv-shoot-674"}
JOBS=${JOBS:-4}
IGNORE=${IGNORE:-ignore-presentation-0091.re}
export MIN_FREE_GB=${MIN_FREE_GB:-24}

h() { md5sum "$@" 2>/dev/null | md5sum | cut -c1-12; }
ORACLE_H=$(h $L/cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0/tModLoader.dll)
CLIENT_H=$(h $CM/tml/src/tModLoader/Terraria/bin/Release/net8.0/tModLoader.dll)
TOOLS_H=$(h $CMS/run.sh $CMS/analyze.sh $CMS/rngcmp.py $CMS/firstdiv.py \
	$CMS/lightlog.py $CMS/$IGNORE $CMS/ignore-client-statics.re $CMS/warmcmp.py "$0")

ticks_of() { grep -o '"ticks_run": [0-9]*' "$1/statelog/statelog.json" 2>/dev/null | grep -o '[0-9]*$'; }

run_one() {
	local r=$1 R=$D/runs/$1 key n cache row t0 nt ct rng lines light s tol out bad res det
	[ -f "$R/run.conf" ] && [ -f "$R/statelog/statelog.json" ] \
		|| { printf '%-12s %-26s %8s %6s  %s\n' incomplete "$r" - - "no oracle recording" > "$OUT/rows/$r"; return; }
	key=$ORACLE_H-$CLIENT_H-$TOOLS_H-$(h "$R/statelog/statelog.json" "$R/run.conf")
	cache=$OUT/cache/$r.$key
	if [ -z "${FORCE:-}" ] && [ -f "$cache" ]; then
		sed 's/$/  (cached)/' "$cache" > "$OUT/rows/$r"; return
	fi
	n=cs-$r; nt=$(ticks_of "$R"); t0=$SECONDS
	# A warm batch already ran it (secs = its share of the batch's wall time).
	local how=""
	if [ -f "$OUT/warm/$r.secs" ] && [ "$(ticks_of "$CM/runs/$n")" = "$nt" ]; then
		t0=$(( SECONDS - $(cat "$OUT/warm/$r.secs") )); how=" (warm)"
	elif [ "${ANALYZE_ONLY:-0}" = 1 ] && [ "$(ticks_of "$CM/runs/$n")" = "$nt" ]; then
		how=" (re-analysed)"  # the kept client run (a DIFF), analysed again with the current tools
	else
		( cd $CM && TIMEOUT=$(( nt / 6 + 900 )) $L/out/cs/statelog-dev/slot.sh $CMS/run.sh $n $R > logs/$n.out 2>&1 )
	fi
	ct=$(ticks_of "$CM/runs/$n")
	if [ "${ct:-0}" != "$nt" ]; then
		row="incomplete client ran ${ct:-0} of $nt ticks ($(tail -n 1 $CM/logs/$n.out))"
	else
		# lightlog's three stages run alongside analyze.sh (rngcmp + firstdiv): five readers at once.
		haslight=""; [ -f "$R/statelog/light.zst" ] && [ -f "$CM/runs/$n/statelog/light.zst" ] && haslight=1
		if [ -n "$haslight" ]; then
			for s in S P B; do
				( cd $CM && uv run -q --offline --no-project --with zstandard --with numpy python $CMS/lightlog.py diff $R/statelog runs/$n/statelog --stage $s --show 1 > logs/an-$n-light$s.txt 2> logs/an-$n-light$s.err ) &
			done
		fi
		( cd $CM && $CMS/analyze.sh $n $R/statelog > /dev/null )
		wait
		rng=$(grep -m1 '^first in-update difference' $CM/logs/an-$n-rng.txt | sed 's/.*: //')
		lines=$(cd $CM && IGNORE=$IGNORE CMS=$CMS python3 - $n <<'PY'
import os, re, sys
pat = re.compile("|".join(l.strip() for l in open(os.environ["CMS"] + "/" + os.environ["IGNORE"]) if l.strip() and not l.lstrip().startswith("#")))
# "  tN  ticks=K  fields=F  KEY  e.g. ...": KEY may contain spaces (point16(x, y)).
row = re.compile(r"^\s*t\d+\s+ticks=\d+\s+fields=\d+\s+(.*?)\s+e\.g\. ")
for line in open(f"logs/an-{sys.argv[1]}-fd.txt"):
    m = row.match(line)
    if m and not pat.search(m.group(1).replace("[*]", "[0]")):
        print(" ".join(line.split())[:160])
PY
)
		light=""; tol=0; spk=0
		if [ -n "$haslight" ]; then
			for s in S P B; do
				out=$(cat $CM/logs/an-$n-light$s.txt)
				bad=$(echo "$out" | sed -n 's/^records differing: //p')
				tol=$(( tol + $(echo "$out" | sed -n 's/^cosmetic-stream light tolerance: \([0-9]*\).*/\1/p' | head -1 | grep . || echo 0) ))
				spk=$(( ${spk:-0} + $(echo "$out" | sed -n 's/^waterfall-sparkle light tolerance: \([0-9]*\).*/\1/p' | head -1 | grep . || echo 0) ))
				[ "${bad:-0}" != 0 ] && [ -z "$light" ] && light="light $s: $bad records differ; $(echo "$out" | grep -m1 "tick" | cut -c1-120)"
			done
		fi
		if [ "$rng" != none ]; then row="DIFF rng: $rng"
		elif [ -n "$lines" ]; then row="DIFF state ($(echo "$lines" | wc -l) groups): $(echo "$lines" | head -1)"
		elif [ -n "$light" ]; then row="DIFF $light"
		else row="clean"; [ $tol -gt 0 ] && row="clean (cosmetic-stream light tolerance: $tol records)"; [ "${spk:-0}" -gt 0 ] && row="$row (waterfall-sparkle light tolerance: $spk records)"
		fi
	fi
	res=${row%% *}; det=${row#"$res"}; det=${det# }; det="$det${how:-}"
	printf '%-12s %-26s %8s %6s  %s\n' "$res" "$r" "$nt" "$(( SECONDS - t0 ))" "$det" > "$OUT/rows/$r"
	# An unfinished client run may be transient (memory, timeout): not cached.
	[ "$res" = incomplete ] || cp "$OUT/rows/$r" "$cache"
	# Keep a differing client run for diagnosis (out/client-mod/runs/cs-FIXTURE).
	[ "$res" = clean ] && rm -rf "$CM/runs/$n"
}

# Header: the oracle binary and patch level the sweep starts on, and the
# recording level of the fixtures (newest sim patch installed before each
# recording, as run-sweep.sh dates them). The footer re-hashes the oracle.
NEUTRAL=$(grep -Eo '^[0-9]{4}' "$(dirname "$0")/sim-neutral-patches.txt" 2>/dev/null | tr '\n' ' ')
for p in $L/cs/strip/[0-9][0-9][0-9][0-9]-*.patch; do
	n=$(basename "$p"); n=${n%%-*}
	case " $NEUTRAL " in *" $n "*) continue;; esac
	echo "$(stat -c %Y "$p") $n"
done | sort -n > "$OUT/patches.txt"
LEVELS=$(for r in $FIXTURES; do
	f=$D/runs/$r/statelog/statelog.json; [ -f "$f" ] || { echo none; continue; }
	awk -v t="$(stat -c %Y "$f")" '$1 <= t { n = $2 } END { print n ? n : "?" }' "$OUT/patches.txt"
done | sort | uniq -c | awk '{printf "%s%s x%s", (NR > 1 ? ", " : ""), $2, $1}')
echo "client-sweep start $(date '+%F %T %Z'): oracle dll $ORACLE_H, sim patch level $(tail -1 "$OUT/patches.txt" | cut -d' ' -f2) (newest installed $(ls $L/cs/strip/ | grep -oE '^[0-9]{4}' | sort | tail -1)), client $CLIENT_H, tools $TOOLS_H"
echo "recording levels: $LEVELS"
T0=$SECONDS
rm -f "$OUT"/rows/*
rm -rf "$OUT/warm"

# Warm self-test (see the header); prints the reason and returns 1 on failure.
warm_selftest() {
	local A=${WARM_A:-v3-walk-256} B=${WARM_B:-fk-moonlord} key v
	# The self-test fixtures come from the live recordings even when
	# FIXTURE_DIR points elsewhere (sampled windows, snapshots).
	local D=${WARM_DIR:-$L/out/cs/statelog-dev}
	[ -f "$D/runs/$A/run.conf" ] && [ -f "$D/runs/$B/run.conf" ] || { echo "warm self-test: $A or $B has no recording in $D"; return 1; }
	key=$OUT/cache/warm-selftest.$CLIENT_H-$TOOLS_H-$(h "$D/runs/$A/run.conf" "$D/runs/$B/run.conf" "$D/runs/$A/statelog/statelog.json")
	if [ -f "$key" ]; then v=$(cat "$key"); echo "warm self-test (cached): $v"; [ "${v%%:*}" = pass ]; return; fi
	printf 'cs-wst-a1 %s\ncs-wst-b %s\ncs-wst-a2 %s\n' "$D/runs/$A" "$D/runs/$B" "$D/runs/$A" > "$OUT/warm/selftest.list"
	( cd $CM && $L/out/cs/statelog-dev/slot.sh $CMS/run.sh cs-wst-cold "$D/runs/$A" > logs/cs-wst-cold.out 2>&1 )
	( cd $CM && TIMEOUT=1800 $L/out/cs/statelog-dev/slot.sh $CMS/run.sh --batch cs-wst-batch "$OUT/warm/selftest.list" > logs/cs-wst-batch.out 2>&1 )
	local out1 out2 rc1 rc2
	out1=$(cd $CM && uv run -q --offline --no-project --with zstandard python $CMS/warmcmp.py runs/cs-wst-cold/statelog runs/cs-wst-a1/statelog 2>&1); rc1=$?
	out2=$(cd $CM && uv run -q --offline --no-project --with zstandard python $CMS/warmcmp.py runs/cs-wst-cold/statelog runs/cs-wst-a2/statelog 2>&1); rc2=$?
	if [ $rc1 = 0 ] && [ $rc2 = 0 ]; then
		v="pass: $A cold vs warm $A,$B,$A: $(echo "$out2" | head -3 | paste -sd';')"
		rm -rf $CM/runs/cs-wst-*
	else
		v="FAIL: $A cold vs warm first $A: $(echo "$out1" | grep -v '^same' | paste -sd';'); vs warm second $A (after $B): $(echo "$out2" | paste -sd';') (runs kept: $CM/runs/cs-wst-*)"
	fi
	echo "$v" > "$key"; echo "warm self-test: $v"
	[ "${v%%:*}" = pass ]
}

# Run the uncached fixtures in warm batches: at most BATCH per launch, at
# least JOBS launches when there are that many fixtures, filled longest first
# onto the batch with the least work (ticks / 6 s + 15 s each). Each batch
# analyses its own fixtures (run_one) as soon as its launch ends.
warm_batches() {
	local r R pending="" nb k list t n
	for r in $FIXTURES; do
		R=$D/runs/$r
		[ -f "$R/run.conf" ] && [ -f "$R/statelog/statelog.json" ] || continue
		[ -z "${FORCE:-}" ] && [ -f "$OUT/cache/$r.$ORACLE_H-$CLIENT_H-$TOOLS_H-$(h "$R/statelog/statelog.json" "$R/run.conf")" ] && continue
		echo "$(( $(ticks_of "$R") / 6 + 15 )) $r"
	done | sort -rn > "$OUT/warm/pending"
	n=$(wc -l < "$OUT/warm/pending"); [ "$n" -gt 0 ] || return 0
	nb=$(( (n + ${BATCH:-8} - 1) / ${BATCH:-8} )); [ $nb -lt $JOBS ] && nb=$(( n < JOBS ? n : JOBS ))
	python3 - "$OUT/warm" $nb ${BATCH:-8} "$D/runs" <<'PY'
import sys
out, nb, cap, runs = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
bins = [[0, []] for _ in range(nb)]
for line in open(f"{out}/pending"):
    cost, r = line.split()
    b = min((x for x in bins if len(x[1]) < cap), key=lambda x: x[0])
    b[0] += int(cost); b[1].append(r)
for k, (_, rs) in enumerate(bins, 1):
    with open(f"{out}/batch-{k}.list", "w") as f:
        f.writelines(f"cs-{r} {runs}/{r}\n" for r in rs)
PY
	for k in $(seq 1 $nb); do
		list=$OUT/warm/batch-$k.list
		while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done
		(
			local sum=0 m bn; m=$(wc -l < "$list"); t=$SECONDS
			while read -r bn _; do sum=$(( sum + $(ticks_of "$D/runs/${bn#cs-}") / 6 + 120 )); done < "$list"
			( cd $CM && TIMEOUT=$(( sum + 900 )) $L/out/cs/statelog-dev/slot.sh $CMS/run.sh --batch cs-batch-$k "$list" > logs/cs-batch-$k.out 2>&1 )
			t=$(( SECONDS - t ))
			echo "warm batch $k: $m fixtures, ${t}s"
			while read -r bn _; do echo $(( t / m )) > "$OUT/warm/${bn#cs-}.secs"; done < "$list"
			rm -rf $CM/runs/cs-batch-$k
			while read -r bn _; do run_one "${bn#cs-}"; done < "$list"
		) &
	done
	wait
}

if [ "${WARM:-0}" = 1 ]; then
	mkdir -p "$OUT/warm"
	if warm_selftest; then warm_batches; else echo "warm mode refused: running cold"; fi
fi
for r in $FIXTURES; do
	[ -f "$OUT/rows/$r" ] && continue  # done by a warm batch
	while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done
	run_one "$r" &
done
wait
echo "client-sweep oracle $ORACLE_H client $CLIENT_H tools $TOOLS_H: $(echo $FIXTURES | wc -w) fixtures in $(( SECONDS - T0 ))s, JOBS=$JOBS"
ORACLE_END=$(h $L/cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0/tModLoader.dll)
[ "$ORACLE_END" = "$ORACLE_H" ] || echo "WARNING: the oracle dll changed during the sweep: $ORACLE_H -> $ORACLE_END (recordings made after the change may not match rows judged before it)"
for k in clean DIFF incomplete; do printf '  %-10s %d\n' $k "$(cat "$OUT"/rows/* | grep -c "^$k ")"; done
echo
printf '%-12s %-26s %8s %6s  %s\n' result fixture ticks secs detail
for r in $FIXTURES; do cat "$OUT/rows/$r"; done
