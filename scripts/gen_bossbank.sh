#!/usr/bin/env bash
# gen_bossbank.sh - build and verify multi-seed boss scenario banks.
#
#   scripts/gen_bossbank.sh [--bosses "king_slime eoc queen_bee wof"]
#                           [--worldbank DIR] [--out DIR] [--jobs N] [--force]
#
# For every boss and every world in WORLDBANK/train_31.txt and
# WORLDBANK/holdout.txt: boss_scen writes OUT/<boss>/<split>/sN, then
# boss_smoke (full mode, legal summon item, full boss life) fights it to the
# end. A world enters OUT/<boss>/{train,holdout}.txt when every tick ran
# clean and the kill path is proven: exit 0 (the scripted bot killed the
# boss), or exit 3 (clean, but the bot lost) followed by a clean kill at 25%
# boss life (--hp-pct 25, the training curriculum). A tick error
# (UNIMPLEMENTED included) or a boss_scen failure keeps the world out and
# fails the script. OUT/<boss>/manifest.tsv: boss, split, seed, full-life
# exit, kill-path check, scenario, receipts.
# Build the tools first: scripts/build_boss_tools.sh.

set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="$REPO/out/hellstone/boss"
WORLDBANK="$HOME/dev/luminite/out/worldbank"
OUT="$HOME/dev/luminite/out/bossbank"
BOSSES="king_slime eoc queen_bee wof"
JOBS=8
FORCE=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --bosses)    BOSSES="$2"; shift 2 ;;
        --worldbank) WORLDBANK="$2"; shift 2 ;;
        --out)       OUT="$2"; shift 2 ;;
        --jobs)      JOBS="$2"; shift 2 ;;
        --force)     FORCE=1; shift ;;
        *) echo "unknown option $1" >&2; exit 2 ;;
    esac
done
for b in boss_scen boss_smoke; do
    [[ -x "$BIN/$b" ]] || { echo "missing $BIN/$b (run scripts/build_boss_tools.sh)" >&2; exit 2; }
done

one() { # boss split world_scenario_dir
    local boss="$1" split="$2" src="$3"
    local seed; seed="$(basename "$(dirname "$src")")"
    local dst="$OUT/$boss/$split/$seed" log="$OUT/$boss/logs/$split-$seed.log"
    local rc=0 krc=0 line kill="full"
    if [[ $FORCE == 1 || ! -f "$dst/scenario/manifest.json" ]]; then
        rm -rf "$dst"
        if ! "$BIN/boss_scen" --in "$src" --out "$dst" --boss "$boss" > "$log" 2>&1; then
            printf '%s\t%s\t%s\tscen_fail\t-\t-\t%s\n' "$boss" "$split" "$seed" \
                "$(tail -1 "$log" | tr '\t' ' ')"
            rm -rf "$dst"
            return 0
        fi
    fi
    "$BIN/boss_smoke" --scen "$dst/scenario" --boss "$boss" --quiet 1 >> "$log" 2>&1 || rc=$?
    line="$(grep -E '^(PASS|FAIL)' "$log" | tail -1 | tr '\t' ' ')"
    if [[ $rc == 3 ]]; then
        # The bot lost cleanly: check the kill path (death events, loot,
        # StartHardmode) with the training curriculum's 25% boss life.
        "$BIN/boss_smoke" --scen "$dst/scenario" --boss "$boss" --quiet 1 --hp-pct 25 \
            >> "$log" 2>&1 || krc=$?
        kill="hp25_exit$krc"
        line="$line | $(grep -E '^(PASS|FAIL)' "$log" | tail -1 | tr '\t' ' ')"
    fi
    printf '%s\t%s\t%s\texit%d\t%s\t%s\t%s\n' "$boss" "$split" "$seed" "$rc" "$kill" \
        "$dst/scenario" "$line"
}
export -f one
export BIN OUT FORCE

fail=0
for boss in $BOSSES; do
    mkdir -p "$OUT/$boss/train" "$OUT/$boss/holdout" "$OUT/$boss/logs"
    {
        sed 's/^/train /' "$WORLDBANK/train_31.txt"
        sed 's/^/holdout /' "$WORLDBANK/holdout.txt"
    } | xargs -P "$JOBS" -n 2 bash -c 'one "'"$boss"'" "$0" "$1"' \
        | sort -t$'\t' -k2,2 -k3,3V > "$OUT/$boss/manifest.tsv"
    for split in train holdout; do
        awk -F'\t' -v s="$split" '$2 == s && ($4 == "exit0" || ($4 == "exit3" && $5 == "hp25_exit0")) {print $6}' \
            "$OUT/$boss/manifest.tsv" > "$OUT/$boss/$split.txt"
    done
    kills=$(awk -F'\t' '$4 == "exit0"' "$OUT/$boss/manifest.tsv" | wc -l)
    clean=$(awk -F'\t' '$4 == "exit3" && $5 == "hp25_exit0"' "$OUT/$boss/manifest.tsv" | wc -l)
    bad=$(awk -F'\t' '!($4 == "exit0" || ($4 == "exit3" && $5 == "hp25_exit0"))' "$OUT/$boss/manifest.tsv" | wc -l)
    echo "$boss kills=$kills clean_bot_loss=$clean failed=$bad train=$(wc -l < "$OUT/$boss/train.txt") holdout=$(wc -l < "$OUT/$boss/holdout.txt")"
    [[ $bad -eq 0 ]] || fail=1
done
exit $fail
