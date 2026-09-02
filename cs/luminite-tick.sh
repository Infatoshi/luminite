#!/usr/bin/env bash
# Tick checkpoint harness. Config is a flat key=value file; no TERRARL_ vars.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$HERE"
while [[ ! -f "$REPO/AGENTS.md" ]]; do
	if [[ "$REPO" == / ]]; then
		echo "luminite-tick.sh: AGENTS.md not found" >&2
		exit 2
	fi
	REPO="$(cd "$REPO/.." && pwd)"
done
CS="$REPO/cs"
BIN="$CS/tModLoader/src/tModLoader/Terraria/bin/Release/net8.0"
DLL="$BIN/tModLoader.dll"
OUT="${LUMINITE_OUT:-/home/infatoshi/dev/luminite/out/cs/tick}"
CONTENT="${TERRARIA_CONTENT:-/home/infatoshi/.steam/debian-installation/steamapps/common/Terraria/Content}"
WORLDGEN_CKPT="/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b107"
WORLDGEN_SCHEMA="/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/schema-a/schema/luminite-checkpoint.schema.json"
if [[ -z "${DOTNET:-}" ]]; then
	if command -v dotnet >/dev/null 2>&1; then
		DOTNET="$(command -v dotnet)"
	elif [[ -x "$HOME/dotnet/dotnet" ]]; then
		DOTNET="$HOME/dotnet/dotnet"
		export DOTNET_ROOT="$HOME/dotnet"
	elif [[ -x /home/infatoshi/dotnet/dotnet ]]; then
		DOTNET="/home/infatoshi/dotnet/dotnet"
		export DOTNET_ROOT="/home/infatoshi/dotnet"
	else
		DOTNET="dotnet"
	fi
fi

usage() {
	echo "usage: $0 <schema|selftest|scenario|capture|restore|diff|step|tape> [args]" >&2
	exit 2
}

need() {
	if [[ ! -x "$DOTNET" && "$DOTNET" != dotnet ]]; then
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
		echo "schema_directory = $OUT/schema-v3"
		echo "store_directory = $OUT/store"
		echo "worldgen_checkpoint = $WORLDGEN_CKPT"
		echo "worldgen_schema_json = $WORLDGEN_SCHEMA"
		echo "loadout = copper_shortsword,copper_pickaxe,copper_axe"
		echo "time = 13500"
		echo "day_time = true"
		echo "moon_phase = 0"
		echo "raining = false"
		echo "wind = 0"
		echo "dedicated_server = true"
		for extra in "$@"; do
			echo "$extra"
		done
	} >"$path"
}

run_oracle() {
	local op="$1"
	local conf="$2"
	local output="$3"
	mkdir -p "$(dirname "$output")" "$OUT/save" "$OUT/schema-v3" "$OUT/store" "$OUT/tmp"
	(cd "$BIN" && TMPDIR="$OUT/tmp" MONOMOD_HelperDropPath="$OUT/tmp" "$DOTNET" tModLoader.dll --luminite-tick "$op" --conf "$conf" --output "$output")
}

cmd="${1:-}"
[[ -n "$cmd" ]] || usage
shift || true
need
mkdir -p "$OUT"

case "$cmd" in
	schema)
		write_conf "$OUT/schema.conf"
		run_oracle schema "$OUT/schema.conf" "$OUT/schema.json"
		;;
	selftest)
		mkdir -p "$OUT/selftest-tick_codec"
		write_conf "$OUT/selftest.conf"
		run_oracle selftest "$OUT/selftest.conf" "$OUT/selftest-tick_codec"
		;;
	scenario)
		dest="$OUT/scenario"
		extras=()
		if [[ $# -gt 0 && "$1" != *=* ]]; then
			dest="$1"
			shift
		fi
		while [[ $# -gt 0 ]]; do
			extra="$1"
			shift
			if [[ "$extra" == *=* && "$extra" != *" = "* ]]; then
				extras+=("${extra%%=*} = ${extra#*=}")
			else
				extras+=("$extra")
			fi
		done
		write_conf "$OUT/scenario.conf" "${extras[@]}"
		run_oracle scenario "$OUT/scenario.conf" "$dest"
		;;
	capture)
		input="${1:?input checkpoint dir}"
		dest="${2:-$OUT/capture}"
		write_conf "$OUT/capture.conf" "input = $input"
		run_oracle capture "$OUT/capture.conf" "$dest"
		;;
	restore)
		input="${1:?input checkpoint dir}"
		dest="${2:-$OUT/restore.json}"
		write_conf "$OUT/restore.conf" "input = $input"
		run_oracle restore "$OUT/restore.conf" "$dest"
		;;
	diff)
		actual="${1:?actual checkpoint dir}"
		expected="${2:?expected checkpoint dir}"
		dest="${3:-$OUT/diff.json}"
		write_conf "$OUT/diff.conf" "input = $actual" "expected = $expected"
		run_oracle diff "$OUT/diff.conf" "$dest"
		;;
	step)
		input="${1:?input checkpoint dir}"
		phase="${2:?phase}"
		if [[ "${3:-}" =~ ^[0-9]+$ ]]; then
			slot="$3"
			dest="${4:-$OUT/step}"
			write_conf "$OUT/step.conf" "input = $input" "phase = $phase" "slot = $slot"
		else
			dest="${3:-$OUT/step}"
			write_conf "$OUT/step.conf" "input = $input" "phase = $phase"
		fi
		run_oracle step "$OUT/step.conf" "$dest"
		;;
	tape)
		input="${1:?input checkpoint dir}"
		dest="${2:-$OUT/tape}"
		ticks="${3:-64}"
		extras=("input = $input" "ticks = $ticks")
		if [[ -n "${4:-}" ]]; then
			extras+=("tape = $4")
		fi
		if [[ -n "${5:-}" ]]; then
			extras+=("checkpoint_every = $5")
		fi
		if [[ -n "${6:-}" ]]; then
			extras+=("digest_every = $6")
		fi
		write_conf "$OUT/tape.conf" "${extras[@]}"
		run_oracle tape "$OUT/tape.conf" "$dest"
		;;
	*)
		usage
		;;
esac
