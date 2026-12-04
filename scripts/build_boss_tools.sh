#!/usr/bin/env bash
# build_boss_tools.sh - build boss_env.o, boss_scen and boss_smoke without
# touching hellstone/tick.mk (the boss tools link the shared tick driver
# objects, $(TICK_DRIVER_OBJS), exactly like progression_smoke).
#
#   scripts/build_boss_tools.sh [LUMINITE_ROOT]
#
# Outputs out/hellstone/boss/{boss_env.o,boss_scen,boss_smoke} in this
# checkout. LUMINITE_ROOT (build-time data root) defaults to ~/dev/luminite,
# where the oracle tables and worldbank live.

set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ROOT="${1:-${LUMINITE_ROOT:-$HOME/dev/luminite}}"
HS="$REPO/hellstone"
OUT="$REPO/out/hellstone"
BOSS="$OUT/boss"
JOBS="${JOBS:-$(nproc)}"

mkdir -p "$BOSS"

# The shared driver objects (no-op when current).
make -C "$HS" -j"$JOBS" -s LUMINITE_ROOT="$ROOT" "$OUT/obj-tick/.driver"

# Ask make for the exact flags and object list.
q() {
    make -C "$HS" -s --no-print-directory LUMINITE_ROOT="$ROOT" \
        --eval="boss-print-var: ; @echo \$($1)" boss-print-var
}
CC_BIN="$(q CC)"
CFLAGS="$(q CFLAGS)"
TICK_INC="$(q TICK_INC)"
LDLIBS="$(q LDLIBS)"
OBJS="$(q TICK_DRIVER_OBJS)"

cd "$HS"
# shellcheck disable=SC2086
$CC_BIN $CFLAGS $TICK_INC -c src/tick/boss_env.c -o "$BOSS/boss_env.o"
for t in boss_scen boss_smoke; do
    # shellcheck disable=SC2086
    $CC_BIN $CFLAGS $TICK_INC -o "$BOSS/$t" "tests/$t.c" "$BOSS/boss_env.o" $OBJS $LDLIBS
done
echo "built $BOSS/boss_env.o $BOSS/boss_scen $BOSS/boss_smoke (LUMINITE_ROOT=$ROOT)"
