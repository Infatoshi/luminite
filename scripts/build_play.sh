#!/usr/bin/env bash
# build_play.sh: compile out/hellstone/luminite_play cleanly on both
# Linux (tetra) and macOS Apple Silicon (Homebrew sdl2-compat / sdl2,
# openssl, zstd) without modifying the root Makefile.
#
# Usage:
#   scripts/build_play.sh [LUMINITE_ROOT=/path] [TOWN_NAMES_JSON=/path/Town.json]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
HS="$ROOT/hellstone"
OUT="$ROOT/out/hellstone"

EXTRA_CFLAGS_ADD=""
EXTRA_LDFLAGS_ADD=""
SDL_CFLAGS=""
SDL_LIBS=""
HAVE_SDL2=0

if [[ "$(uname -s)" == "Darwin" ]]; then
    JOBS="${JOBS:-$(sysctl -n hw.ncpu)}"
    EXTRA_CFLAGS_ADD="-Wno-unused-but-set-variable -Wno-deprecated-declarations -Wno-bitwise-instead-of-logical -Wno-misleading-indentation -Wno-literal-range"
    if command -v brew >/dev/null 2>&1; then
        for pkg in openssl@4 openssl@3 openssl; do
            p="$(brew --prefix "$pkg" 2>/dev/null || true)"
            if [[ -n "$p" && -d "$p/include" ]]; then
                EXTRA_CFLAGS_ADD="$EXTRA_CFLAGS_ADD -I$p/include"
                EXTRA_LDFLAGS_ADD="$EXTRA_LDFLAGS_ADD -L$p/lib"
                break
            fi
        done
        zp="$(brew --prefix zstd 2>/dev/null || true)"
        if [[ -n "$zp" && -d "$zp/include" ]]; then
            EXTRA_CFLAGS_ADD="$EXTRA_CFLAGS_ADD -I$zp/include"
            EXTRA_LDFLAGS_ADD="$EXTRA_LDFLAGS_ADD -L$zp/lib"
        fi
        for spkg in sdl2-compat sdl2; do
            sp="$(brew --prefix "$spkg" 2>/dev/null || true)"
            if [[ -n "$sp" && -d "$sp/include/SDL2" ]]; then
                SDL_CFLAGS="-I$sp/include/SDL2 -D_THREAD_SAFE"
                SDL_LIBS="-L$sp/lib -lSDL2 -Wl,-framework,Cocoa"
                HAVE_SDL2=1
                break
            fi
        done
    fi
else
    JOBS="${JOBS:-$(nproc)}"
fi

if [[ $HAVE_SDL2 -eq 0 ]] && command -v pkg-config >/dev/null 2>&1; then
    if pkg-config --exists sdl2 2>/dev/null; then
        SDL_CFLAGS="$(pkg-config --cflags sdl2)"
        SDL_LIBS="$(pkg-config --libs sdl2)"
        HAVE_SDL2=1
    fi
fi

MAKE_ARGS=()
for arg in "$@"; do
    MAKE_ARGS+=("$arg")
done

has_town=0
for arg in "${MAKE_ARGS[@]:-}"; do
    [[ "$arg" == TOWN_NAMES_JSON=* ]] && has_town=1
done
if [[ $has_town -eq 0 ]]; then
    for cand in \
        "$ROOT/out/Town.json" \
        "$HOME/dev/luminite/out/Town.json" \
        "$ROOT/cs/tModLoader/src/tModLoader/Terraria/Localization/Content/en-US/Town.json"; do
        if [[ -r "$cand" ]]; then
            MAKE_ARGS+=("TOWN_NAMES_JSON=$cand")
            break
        fi
    done
fi

if [[ -n "$EXTRA_CFLAGS_ADD" ]]; then
    MAKE_ARGS+=("EXTRA_CFLAGS=$EXTRA_CFLAGS_ADD")
fi

# When building on a checkout without the C# oracle dumps (e.g. macOS laptop),
# reuse the checked-in C tables under hellstone/src/tables instead of regenerating.
OLD_TABLE_ARGS=()
lroot="$ROOT"
for arg in "${MAKE_ARGS[@]:-}"; do
    [[ "$arg" == LUMINITE_ROOT=* ]] && lroot="${arg#LUMINITE_ROOT=}"
done
if [[ ! -d "$lroot/out/cs/tables" && -f "$HS/src/tables/item_defaults.c" ]]; then
    mkdir -p "$OUT/stamps"
    for mkf in "$HS"/tables/*.mk; do
        tname="$(basename "$mkf" .mk)"
        stamp="$OUT/stamps/tables-$tname.gen"
        [[ -f "$stamp" ]] || touch "$stamp"
        OLD_TABLE_ARGS+=(-o "../out/hellstone/stamps/tables-$tname.gen")
    done
fi

mkdir -p "$OUT"
make -C "$HS" -j"$JOBS" -s "${OLD_TABLE_ARGS[@]}" "${MAKE_ARGS[@]}" ../out/hellstone/obj-tick/.driver

q() {
    printf 'play-print-var:\n\t@echo $(%s)\n' "$1" | \
        make -C "$HS" -s --no-print-directory "${MAKE_ARGS[@]}" -f Makefile -f - play-print-var
}

CC_BIN="${CC_REAL:-$(q LINK_CC_REAL)}"
CFLAGS="$(q CFLAGS)"
TICK_INC="$(q TICK_INC)"
LDLIBS="$(q LDLIBS)"
OBJS="$(q TICK_DRIVER_OBJS)"

SDL_DEF=""
if [[ $HAVE_SDL2 -eq 1 ]]; then
    SDL_DEF="-DLUMINITE_HAVE_SDL2=1"
else
    echo "note: SDL2 dev headers not found; building luminite_play in headless-only mode" >&2
fi

# luminite_atlas.h (untouched shared header) uses implicit float/int blitting math.
PLAY_CFLAGS="$CFLAGS -O3 -Wno-conversion -Wno-sign-conversion -Wno-float-conversion"

cd "$HS"
# shellcheck disable=SC2086
$CC_BIN $PLAY_CFLAGS $TICK_INC -Itools $SDL_DEF $SDL_CFLAGS \
    -o "$OUT/luminite_play" tools/luminite_play.c \
    $OBJS $EXTRA_LDFLAGS_ADD $SDL_LIBS $LDLIBS

echo "built $OUT/luminite_play (sdl2=$HAVE_SDL2)"
