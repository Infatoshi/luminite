#!/usr/bin/env bash
# build_rdc.sh MAIN.cu OUT [nvcc flags...]: the GPU arena in separate units.
# UNITS_ONLY=1 builds and prints only the lift unit objects.
#
# One translation unit per lifted hellstone file (gen_device.py writes
# gen_lift/NS.inc and gen_lift/units.txt) plus MAIN.cu (bench_env.cu,
# gpu_parity.cu, ...) for the hand-written slim and the kernels, compiled
# with -rdc and device-linked. make rebuilds only the units whose sources
# changed, in parallel; ccache keeps units across builds. Run gen_slim.py
# and gen_device.py first (out/arena/qb.sh does). NVCC_ARCH picks the
# GPU (default sm_120, Tetra; sm_86 on Anvil).
#   build_rdc.sh ../puffer/terraria/bench_env.cu ../../out/arena/bench_env_rdc -O3
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
main="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
out="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"
shift 2
flags="$*"
pl="${PUFFERLIB:-$HOME/dev/pufferlib-lum}"
arch="${NVCC_ARCH:-sm_120}"
key="$(echo "$main $flags $arch" | md5sum | cut -c1-10)"
dir="$repo/out/arena/rdc/$key"
mkdir -p "$dir"
export PATH=/usr/local/cuda/bin:$PATH
nv="ccache nvcc -std=c++17 -fmad=false -arch=$arch -rdc=true -DPRECISION_FLOAT -DTG_RDC -Xptxas -w"
inc="-I$here -I$repo/stardust/puffer/terraria -I$pl -I$pl/src -I$pl/vendor -I$pl/raylib-5.5_linux_amd64/include"
units="$(cat "$here/gen_lift/units.txt")"
{
    echo "all: $out"
    objs=""
    for u in $units; do
        # The unit's wrapper (rewritten only when its text changes).
        w="$dir/$u.cu"
        txt="#define TG_RDC_UNIT_$u 1
#include \"arena_core.h\"
#include \"gen_lift/$u.inc\"
#include \"arena_player_post.h\""
        [ -f "$w" ] && [ "$(cat "$w")" = "$txt" ] || printf '%s\n' "$txt" > "$w"
        echo "$dir/$u.o: $w $here/gen_lift/$u.inc $here/*.h $here/*.inc"
        echo "	@/usr/bin/time -f '%e s $u' $nv $flags $inc -dc $w -o $dir/$u.o"
        objs="$objs $dir/$u.o"
    done
    echo "units: $objs"
    echo "$dir/main.o: $main $here/*.h $here/*.inc $repo/stardust/puffer/terraria/terraria.cu"
    echo "	@/usr/bin/time -f '%e s main' $nv $flags -DTG_RDC_MAIN $inc -dc $main -o $dir/main.o"
    echo "$out: $dir/main.o$objs"
    echo "	@/usr/bin/time -f '%e s link' nvcc -arch=$arch -rdc=true $dir/main.o$objs -o $out -lcurand"
} > "$dir/Makefile"
# UNITS_ONLY=1: compile the lift units only and print their objects (the
# rdc trainer build, stardust/puffer/build_rdc_trainer.sh, links them).
if [ -n "${UNITS_ONLY:-}" ]; then
    make -s -j"${JOBS:-32}" -f "$dir/Makefile" units >&2
    for u in $units; do printf '%s ' "$dir/$u.o"; done
    echo
    exit 0
fi
make -s -j"${JOBS:-32}" -f "$dir/Makefile"
echo "built $out"
