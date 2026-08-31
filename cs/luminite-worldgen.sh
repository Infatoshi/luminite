#!/usr/bin/env bash
# Oracle checkpoint harness. Config is a flat key=value file; no TERRARL_ vars.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$HERE"
while [[ ! -f "$REPO/AGENTS.md" ]]; do
	if [[ "$REPO" == / ]]; then
		echo "luminite-worldgen.sh: AGENTS.md not found" >&2
		exit 2
	fi
	REPO="$(cd "$REPO/.." && pwd)"
done
CS="$REPO/cs"
BIN="$CS/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0"
DLL="$BIN/tModLoader.dll"
OUT="${LUMINITE_OUT:-$REPO/out/cs/b2-hardening}"
CONTENT="${TERRARIA_CONTENT:-/home/infatoshi/.steam/debian-installation/steamapps/common/Terraria/Content}"
MAPS="${CENSUS_MAPS:-/home/infatoshi/dev/luminite/out/cs/grok-worldgen-categories/20260826}"
if [[ -z "${DOTNET:-}" ]]; then
	if command -v dotnet >/dev/null 2>&1; then
		DOTNET="$(command -v dotnet)"
	elif [[ -x "$HOME/dotnet/dotnet" ]]; then
		DOTNET="$HOME/dotnet/dotnet"
		export DOTNET_ROOT="$HOME/dotnet"
	elif [[ -x "$HOME/.local/share/tModLoader/dotnet/dotnet" ]]; then
		DOTNET="$HOME/.local/share/tModLoader/dotnet/dotnet"
	else
		DOTNET="dotnet"
	fi
fi

usage() {
	echo "usage: $0 <schema|selftest|registry|roundtrip|smoke|full|suffix-fresh|capture> [args]" >&2
	exit 2
}

need() {
	if [[ ! -x "$DOTNET" ]]; then
		echo "dotnet not found" >&2
		exit 2
	fi
	if [[ ! -f "$DLL" ]]; then
		echo "missing $DLL; build the Release oracle first" >&2
		exit 2
	fi
	if [[ ! -d "$CONTENT" ]]; then
		echo "missing content_directory: $CONTENT" >&2
		exit 2
	fi
}

write_conf() {
	local path="$1"
	shift
	local include_schema=true
	if [[ "${1:-}" == "--no-schema" ]]; then
		include_schema=false
		shift
	fi
	{
		echo "world.size = small"
		echo "world.game_mode = 0"
		echo "world.evil = 0"
		echo "world.seed = 12345"
		echo "world.name = luminite"
		echo "save_directory = $OUT/save"
		echo "content_directory = $CONTENT"
		echo "locale = en-US"
		echo "calendar_date = 2026-08-26"
		echo "output_overwrite = true"
		if [[ "$include_schema" == true ]]; then
			echo "census_maps_directory = $MAPS"
			echo "schema_directory = $OUT/schema"
			echo "store_directory = $OUT/store"
		fi
		for extra in "$@"; do
			echo "$extra"
		done
	} >"$path"
}

run_oracle() {
	local op="$1"
	local conf="$2"
	local output="$3"
	mkdir -p "$(dirname "$output")" "$OUT/save" "$OUT/schema" "$OUT/store" "$OUT/tmp"
	(cd "$BIN" && TMPDIR="$OUT/tmp" MONOMOD_HelperDropPath="$OUT/tmp" "$DOTNET" tModLoader.dll --luminite-worldgen "$op" --conf "$conf" --output "$output")
}

cmd="${1:-}"
[[ -n "$cmd" ]] || usage
shift || true
need
mkdir -p "$OUT"

case "$cmd" in
	schema)
		write_conf "$OUT/schema-a.conf"
		write_conf "$OUT/schema-b.conf"
		run_oracle schema "$OUT/schema-a.conf" "$OUT/schema-a.json"
		run_oracle schema "$OUT/schema-b.conf" "$OUT/schema-b.json"
		hash_a="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["schema_sha256"])' "$OUT/schema-a.json")"
		hash_b="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["schema_sha256"])' "$OUT/schema-b.json")"
		if [[ "$hash_a" != "$hash_b" ]]; then
			echo "schema hash mismatch: $hash_a vs $hash_b" >&2
			exit 1
		fi
		echo "schema_sha256 $hash_a"
		;;
	selftest)
		write_conf "$OUT/selftest.conf"
		run_oracle selftest "$OUT/selftest.conf" "$OUT/selftest.json"
		;;
	registry)
		write_conf "$OUT/registry.conf"
		run_oracle registry "$OUT/registry.conf" "$OUT/registry.json"
		;;
	roundtrip)
		bounds="${1:-all}"
		write_conf "$OUT/roundtrip.conf" "boundaries = $bounds"
		run_oracle roundtrip "$OUT/roundtrip.conf" "$OUT/roundtrip.json"
		;;
	smoke)
		"$0" schema
		"$0" selftest
		write_conf "$OUT/smoke-roundtrip.conf" "boundaries = smoke"
		run_oracle smoke "$OUT/smoke-roundtrip.conf" "$OUT/smoke-roundtrip.json"
		write_conf "$OUT/smoke-capture.conf" "boundaries = 0,1,2,3,4,50,51,79,80,98,99,106,107"
		run_oracle capture "$OUT/smoke-capture.conf" "$OUT/smoke-capture"
		for b in 0 1 2 3 50 79 98 106; do
			nb="$(printf '%d' $((b + 1)))"
			name="$(printf 'b%03d' "$b")"
			nname="$(printf 'b%03d' "$nb")"
			write_conf "$OUT/suffix-$name.conf" \
				"boundary = $b" \
				"start = $b" \
				"end = $nb" \
				"input = $OUT/smoke-capture/$name"
			run_oracle suffix "$OUT/suffix-$name.conf" "$OUT/suffix-$name"
			write_conf "$OUT/diff-$name.conf" --no-schema \
				"input = $OUT/suffix-$name" \
				"expected = $OUT/smoke-capture/$nname"
			if ! run_oracle diff "$OUT/diff-$name.conf" "$OUT/diff-$name.json"; then
				echo "fresh-process suffix failed at boundary $b" >&2
				exit 1
			fi
		done
		echo "smoke ok"
		;;
	full)
		"$0" schema
		"$0" selftest
		write_conf "$OUT/full-roundtrip.conf" "boundaries = all"
		run_oracle full "$OUT/full-roundtrip.conf" "$OUT/full-roundtrip.json"
		echo "full roundtrip ok"
		echo "full fresh-process suffix: $0 suffix-fresh-all"
		;;
	suffix-fresh)
		b="${1:?boundary}"
		nb="$(printf '%d' $((b + 1)))"
		name="$(printf 'b%03d' "$b")"
		nname="$(printf 'b%03d' "$nb")"
		write_conf "$OUT/capture-$name.conf" "boundaries = $b,$nb"
		run_oracle capture "$OUT/capture-$name.conf" "$OUT/capture-$name"
		write_conf "$OUT/suffix-$name.conf" \
			"boundary = $b" "start = $b" "end = $nb" \
			"input = $OUT/capture-$name/$name"
		run_oracle suffix "$OUT/suffix-$name.conf" "$OUT/suffix-$name"
		write_conf "$OUT/diff-$name.conf" --no-schema \
			"input = $OUT/suffix-$name" \
			"expected = $OUT/capture-$name/$nname"
		run_oracle diff "$OUT/diff-$name.conf" "$OUT/diff-$name.json"
		;;
	suffix-fresh-all)
		write_conf "$OUT/capture-all.conf" "boundaries = all"
		run_oracle capture "$OUT/capture-all.conf" "$OUT/capture-all"
		for b in $(seq 0 106); do
			nb="$(printf '%d' $((b + 1)))"
			name="$(printf 'b%03d' "$b")"
			nname="$(printf 'b%03d' "$nb")"
			write_conf "$OUT/suffix-$name.conf" \
				"boundary = $b" "start = $b" "end = $nb" \
				"input = $OUT/capture-all/$name"
			run_oracle suffix "$OUT/suffix-$name.conf" "$OUT/suffix-$name"
			write_conf "$OUT/diff-$name.conf" --no-schema \
				"input = $OUT/suffix-$name" \
				"expected = $OUT/capture-all/$nname"
			if ! run_oracle diff "$OUT/diff-$name.conf" "$OUT/diff-$name.json"; then
				echo "fresh-process suffix failed at boundary $b" >&2
				exit 1
			fi
		done
		;;
	capture)
		bounds="${1:-all}"
		write_conf "$OUT/capture.conf" "boundaries = $bounds"
		run_oracle capture "$OUT/capture.conf" "$OUT/capture"
		;;
	*)
		usage
		;;
esac
