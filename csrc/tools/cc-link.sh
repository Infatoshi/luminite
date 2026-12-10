#!/usr/bin/env bash
# Linker driver for the one-step test recipes ("$(CC) $(CFLAGS) -o BIN
# tests/X.c [more .c] OBJS... LIBS"). Plain cc recompiles every .c argument
# on every relink and ccache cannot cache a compile-and-link call, so a
# change to one tick object recompiled ~310 test sources. This compiles each
# .c argument to its own object through ccache (an unchanged test source is
# a cache hit), then links the objects with mold when it is installed.
# Same compiler, same flags, no LTO: the code is what the one-step call made.
set -euo pipefail
cc=${LINK_CC_REAL:-cc}
ccache=$(command -v ccache || true)
ld=()
command -v mold >/dev/null && ld=(-fuse-ld=mold)
out=
cflags=()
srcs=()
rest=()
prev=
for a in "$@"; do
	if [[ $prev == -o ]]; then out=$a; prev=; rest+=("$a"); continue; fi
	case $a in
	-c|-E|-S|-M|-MM) exec "$cc" "$@" ;;  # not a link: pass through
	-o) prev=-o; rest+=("$a") ;;
	*.c) srcs+=("$a"); rest+=("@SRC${#srcs[@]}@") ;;
	-l*|-L*|-Wl,*|*.o|*.a|*.so) rest+=("$a") ;;
	*) cflags+=("$a"); rest+=("$a") ;;
	esac
done
[[ -n $out && ${#srcs[@]} -gt 0 ]] || exec "$cc" "${ld[@]}" "$@"
objdir="$(dirname "$out")/obj-link/$(basename "$out")"
mkdir -p "$objdir"
objs=()
i=0
for s in "${srcs[@]}"; do
	i=$((i + 1))
	o="$objdir/$(basename "${s%.c}").$i.o"
	${ccache:+"$ccache"} "$cc" "${cflags[@]}" -c "$s" -o "$o"
	objs+=("$o")
done
args=()
for a in "${rest[@]}"; do
	if [[ $a =~ ^@SRC([0-9]+)@$ ]]; then args+=("${objs[$((BASH_REMATCH[1] - 1))]}"); else args+=("$a"); fi
done
exec "$cc" "${ld[@]}" "${args[@]}"
