#!/usr/bin/env bash
# client-sweep.sh [OUT]: replay a fixed set of full-mode fixtures on the real
# client (out/client-mod, llvmpipe) and compare each against its oracle
# recording in out/cs/statelog-dev/runs. Runs on Tetra.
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
# FORCE=1 ignores the cache.
set -u
L=/home/infatoshi/dev/luminite
CM=${CLIENT_MOD_WORK:-$L/out/client-mod}          # client work dir: tml build, runs, logs
CMS=$(cd "$(dirname "$0")/../cs/client-mod" && pwd)  # client mod sources and tools
D=${FIXTURE_DIR:-$L/out/cs/statelog-dev}
OUT=${1:-/home/infatoshi/dev/luminite-lanes/out-client-sweep}
mkdir -p "$OUT/cache" "$OUT/rows"
FIXTURES=${FIXTURES:-"v3-walk-256 v3-full-day-54000 v3-cycle-86400 v3-biome-beach v3-biome-jungle finv-goblin-hm fk-prime-kill fk-qs-kill pf3-wings-fishron-400 pf3-hook-webslinger-300 hm-hallow-night ev-eclipse-1500 pf-mount-240 pf3-minecart-520 wire-mech-a fdd2-w5 fpm-w10 fk-moonlord fk-eol-kill wl-hm-200k hv-pet-5098 pf-dd2-sentry-3824 pf3-armor-molten-400 hv-shoot-674"}
JOBS=${JOBS:-4}
IGNORE=${IGNORE:-ignore-presentation-0091.re}
export MIN_FREE_GB=${MIN_FREE_GB:-24}

h() { md5sum "$@" 2>/dev/null | md5sum | cut -c1-12; }
ORACLE_H=$(h $L/cs/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0/tModLoader.dll)
CLIENT_H=$(h $CM/tml/src/tModLoader/Terraria/bin/Release/net8.0/tModLoader.dll)
TOOLS_H=$(h $CMS/run.sh $CMS/analyze.sh $CMS/rngcmp.py $CMS/firstdiv.py \
	$CMS/lightlog.py $CMS/$IGNORE $CMS/ignore-client-statics.re "$0")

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
	( cd $CM && TIMEOUT=$(( nt / 6 + 900 )) $L/out/cs/statelog-dev/slot.sh $CMS/run.sh $n $R > logs/$n.out 2>&1 )
	ct=$(ticks_of "$CM/runs/$n")
	if [ "${ct:-0}" != "$nt" ]; then
		row="incomplete client ran ${ct:-0} of $nt ticks ($(tail -n 1 $CM/logs/$n.out))"
	else
		# lightlog's three stages run alongside analyze.sh (rngcmp + firstdiv): five readers at once.
		haslight=""; [ -f "$R/statelog/light.zst" ] && [ -f "$CM/runs/$n/statelog/light.zst" ] && haslight=1
		if [ -n "$haslight" ]; then
			for s in S P B; do
				( cd $CM && uv run -q --no-project --with zstandard --with numpy python $CMS/lightlog.py diff $R/statelog runs/$n/statelog --stage $s --show 1 > logs/an-$n-light$s.txt 2> logs/an-$n-light$s.err ) &
			done
		fi
		( cd $CM && $CMS/analyze.sh $n $R/statelog > /dev/null )
		wait
		rng=$(grep -m1 '^first in-update difference' $CM/logs/an-$n-rng.txt | sed 's/.*: //')
		lines=$(cd $CM && IGNORE=$IGNORE CMS=$CMS python3 - $n <<'PY'
import os, re, sys
pat = re.compile("|".join(l.strip() for l in open(os.environ["CMS"] + "/" + os.environ["IGNORE"]) if l.strip() and not l.lstrip().startswith("#")))
for line in open(f"logs/an-{sys.argv[1]}-fd.txt"):
    f = line.split()
    if len(f) >= 4 and f[0].startswith("t") and f[0][1:].isdigit() and not pat.search(f[3].replace("[*]", "[0]")):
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
	res=${row%% *}; det=${row#"$res"}; det=${det# }
	printf '%-12s %-26s %8s %6s  %s\n' "$res" "$r" "$nt" "$(( SECONDS - t0 ))" "$det" > "$OUT/rows/$r"
	# An unfinished client run may be transient (memory, timeout): not cached.
	[ "$res" = incomplete ] || cp "$OUT/rows/$r" "$cache"
	# Keep a differing client run for diagnosis (out/client-mod/runs/cs-FIXTURE).
	[ "$res" = clean ] && rm -rf "$CM/runs/$n"
}

T0=$SECONDS
rm -f "$OUT"/rows/*
for r in $FIXTURES; do
	while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done
	run_one "$r" &
done
wait
echo "client-sweep oracle $ORACLE_H client $CLIENT_H tools $TOOLS_H: $(echo $FIXTURES | wc -w) fixtures in $(( SECONDS - T0 ))s, JOBS=$JOBS"
for k in clean DIFF incomplete; do printf '  %-10s %d\n' $k "$(cat "$OUT"/rows/* | grep -c "^$k ")"; done
echo
printf '%-12s %-26s %8s %6s  %s\n' result fixture ticks secs detail
for r in $FIXTURES; do cat "$OUT/rows/$r"; done
