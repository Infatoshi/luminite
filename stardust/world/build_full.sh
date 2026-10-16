#!/usr/bin/env bash
# build_full.sh [MAIN.cu OUT]: compile the gen_full.py units (-rdc, one
# object per hellstone file, make -j, ccache) and, given MAIN, link it
# with every unit that compiled.
# Run gen_full.py first. NVCC_ARCH picks the GPU (default sm_86); OPT the
# device optimization (default -O2). Errors per unit land in OBJ/<unit>.log.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
gen="$here/gen"
arch="${NVCC_ARCH:-sm_86}"
opt="${OPT:--O2}"
obj="$repo/out/world/obj-$arch${OPT:+$(echo "$OPT" | tr -d ' -')}"
mkdir -p "$obj"
export PATH=/usr/local/cuda/bin:$PATH
nv="ccache nvcc -std=c++17 -x cu -rdc=true -DTR_SLIM_CAPS -DTR_CK_FIELD_CACHE=256 -arch=$arch -fmad=false $opt -Xptxas -w -w -Xcompiler -ffp-contract=off"
inc="-I$here -I$gen/hs/include -I$gen/hs/src/tick -I$gen/hs/src/collision -I$gen/hs/src/world -I$repo/out/hellstone/gen"
{
    echo "all: units"
    # Every unit depends on every generated header (a layout change moves
    # field offsets); ccache keeps units whose preprocessed text is unchanged.
    echo "HDRS := \$(shell find $gen/hs -name '*.h' -o -name '*.inc')"
    objs=""
    while read -r u; do
        [ -n "$u" ] || continue
        o="$obj/$u.o"
        echo "$o: $gen/hs/$u.cu $here/tg_full_pre.h $here/tg_full_post.h $here/tg_tiles.h \$(HDRS)"
        echo "	@mkdir -p $(dirname "$o"); $nv $inc -I$gen/hs/$(dirname "$u") -dc $gen/hs/$u.cu -o $o > $obj/$(echo "$u" | tr / _).log 2>&1 || (rm -f $o; echo FAIL $u; true)"
        objs="$objs $o"
    done < "$gen/units.txt"
    echo "units: $objs"
} > "$obj/Makefile"
make -s -j"${JOBS:-24}" -f "$obj/Makefile" units
echo "units: $(ls "$obj"/*.log | wc -l) logs, $(grep -l ' error' "$obj"/*.log | wc -l) with errors"
if [ $# -ge 2 ]; then
    # MAIN_FLAGS: extra flags for MAIN only (fg_env.cu: -DFG_ENV_MAIN).
    main_o="$obj/main-$(basename "$2").o"
    $nv $inc ${MAIN_FLAGS:-} -dc "$1" -o "$main_o"
    objs="$(sed "s#^#$obj/#; s#\$#.o#" "$gen/units.txt" | while read -r o; do [ -f "$o" ] && echo "$o"; done)"
    nvcc -arch="$arch" -rdc=true "$main_o" $objs -o "$2" -lcuda -lcrypto -lzstd -lm -lpthread -Xlinker --unresolved-symbols=ignore-in-object-files
    echo "built $2"
fi
