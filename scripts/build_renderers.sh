#!/usr/bin/env bash
# build_renderers.sh: build the launch renderers without touching the
# Makefiles. Builds the shared tick driver objects and libhellstone.a through
# make (same flags as every tick tool), then links
#   out/hellstone/worldgen_timelapse  (hellstone/tools/worldgen_timelapse.c)
#   out/hellstone/terraria_render     (hellstone/tools/terraria_render.c)
# like tick.mk's worldgen_scen rule. src/tick/prog_env.c (and
# src/tick/boss_env.c when that file exists) are compiled in, since the
# non-PIC driver objects do not carry them.
# Usage: scripts/build_renderers.sh [TOWN_NAMES_JSON=/path/Town.json]
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
hs=$root/hellstone
out=$root/out/hellstone
mk() { make -s --no-print-directory -C "$hs" "$@"; }
pv() { mk --eval 'print-%: ; @echo $($*)' "print-$1"; }

mk "$@" ../out/hellstone/obj-tick/.driver ../out/hellstone/libhellstone.a
cflags=$(pv CFLAGS)
tinc=$(pv TICK_INC)
ldlibs=$(pv LDLIBS)
objs=$(pv TICK_DRIVER_OBJS)
cc=${CC_REAL:-cc}
# presentation code: implicit int/float conversions are intended here
cflags="$cflags -Wno-conversion -Wno-sign-conversion -Wno-float-conversion -Wno-format-truncation"
extra=(src/tick/prog_env.c)
defs=()
if [[ -f $hs/src/tick/boss_env.c && -f $hs/include/terraria/boss_env.h ]]; then
	extra+=(src/tick/boss_env.c)
	defs+=(-DLUMINITE_HAVE_BOSS_ENV=1)
fi
cd "$hs"
# shellcheck disable=SC2086
$cc $cflags -O3 $tinc -Itools -o "$out/worldgen_timelapse" tools/worldgen_timelapse.c \
	$objs "$out/libhellstone.a" $ldlibs
# shellcheck disable=SC2086
$cc $cflags -O3 $tinc -Itools "${defs[@]}" -o "$out/terraria_render" tools/terraria_render.c \
	"${extra[@]}" $objs "$out/libhellstone.a" $ldlibs
echo "built $out/worldgen_timelapse $out/terraria_render${defs:+ (boss_env)}"
