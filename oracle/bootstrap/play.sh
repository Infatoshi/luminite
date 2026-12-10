#!/usr/bin/env bash
# cs/play.sh - one-command deterministic launch: drops the stripped oracle
# build straight into a fresh world per cs/autoplay.yaml. Reads the config,
# exports the TERRARL_* vars the autoplay patch consumes (the patch series
# is the terra-rl fork; var names stay TERRARL_*), runs under an isolated
# per-run save dir in out/cs/runs/.
#
# TERRARL_REPLAY_PATH=/path/actions.csv ./play.sh replays a recorded action
# trace at 60fps instead of free-running (see strip patch 0011 M10 block).

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LUMINITE="$(cd "$ROOT/.." && pwd)"
TML_DIR="$ROOT/tModLoader"
BIN_DIR="$TML_DIR/src/tModLoader/Terraria/bin/Release/net8.0"
ENTRY_DLL="$BIN_DIR/tModLoader.dll"
CONFIG="${LUMINITE_CONFIG:-$ROOT/autoplay.yaml}"
DOTNET_BREW_PATH="/opt/homebrew/opt/dotnet@8/bin"

log() { printf "\033[1;36m[luminite play]\033[0m %s\n" "$*"; }
fail() { printf "\033[1;31m[luminite play ERROR]\033[0m %s\n" "$*" >&2; exit 1; }

if ! command -v dotnet >/dev/null 2>&1; then
  if [[ -x "$DOTNET_BREW_PATH/dotnet" ]]; then
    export PATH="$DOTNET_BREW_PATH:$PATH"
    export DOTNET_ROOT="/opt/homebrew/opt/dotnet@8/libexec"
  else
    fail "dotnet not found. Install with: brew install dotnet@8"
  fi
fi

[[ -f "$ENTRY_DLL" ]] || fail "oracle binary missing; run: make -C cs strip-oracle"
[[ -f "$CONFIG" ]] || fail "config missing at $CONFIG"

# --- Tiny YAML reader (2-level keys, strips comments/quotes; config is flat) ---
yget() {
  local section="$1" key="$2"
  awk -v sec="$section" -v key="$key" '
    /^[a-zA-Z_]+:[[:space:]]*$/ { cur = $1; sub(/:$/, "", cur); next }
    /^[[:space:]]+[a-zA-Z_]+:/ {
      if (cur != sec) next
      line = $0
      sub(/^[[:space:]]+/, "", line)
      split(line, kv, ":")
      k = kv[1]
      val = substr(line, length(k) + 2)
      sub(/^[[:space:]]+/, "", val)
      sub(/[[:space:]]*#.*$/, "", val)
      sub(/[[:space:]]+$/, "", val)
      gsub(/^["'\'']|["'\'']$/, "", val)
      if (k == key) { print val; exit }
    }
  ' "$CONFIG"
}

map_size()  { case "$1" in small) echo 1;; medium) echo 2;; large) echo 3;; *) echo 1;; esac; }
map_diff()  { case "$1" in classic) echo 0;; expert) echo 1;; master) echo 2;; journey) echo 3;; *) echo 0;; esac; }
map_evil()  { case "$1" in corruption) echo 0;; crimson) echo 1;; *) echo 0;; esac; }
map_pdiff() { case "$1" in classic) echo 0;; mediumcore) echo 1;; hardcore) echo 2;; journey) echo 3;; *) echo 0;; esac; }
map_bool()  { case "$1" in true|yes|1) echo 1;; *) echo 0;; esac; }

WIN_W="$(yget window width)"
WIN_H="$(yget window height)"
W_NAME="$(yget world name)"
W_SIZE="$(map_size "$(yget world size)")"
W_DIFF="$(map_diff "$(yget world difficulty)")"
W_EVIL="$(map_evil "$(yget world evil)")"
W_SEED_RAW="$(yget world seed)"
W_SEED=""
[[ "$W_SEED_RAW" != "random" && -n "$W_SEED_RAW" ]] && W_SEED="$W_SEED_RAW"
P_NAME="$(yget player name)"
P_DIFF="$(map_pdiff "$(yget player difficulty)")"
EXIT_ESC="$(map_bool "$(yget exit on_esc)")"
DELETE_ON_EXIT="$(map_bool "$(yget exit delete_world)")"

# Isolated per-run save dir (players + worlds live here, not in ~/Documents).
TS="$(date +%s)"
RUN_DIR="$LUMINITE/out/cs/runs/$TS"
mkdir -p "$RUN_DIR/Players" "$RUN_DIR/Worlds"

cleanup() {
  if [[ -n "${DOTNET_PID:-}" ]]; then
    kill -TERM "$DOTNET_PID" 2>/dev/null || true
    wait "$DOTNET_PID" 2>/dev/null || true
  fi
  if [[ "$DELETE_ON_EXIT" == "1" ]]; then
    log "cleanup: rm -rf $RUN_DIR"
    rm -rf "$RUN_DIR" || true
  else
    log "preserved run dir: $RUN_DIR"
  fi
}
trap cleanup EXIT INT TERM

export TERRARL_AUTOPLAY=1
# Replay mode runs at normal 60fps so the rendered game is watchable;
# default autoplay runs uncapped with sim-extra-steps for throughput.
if [[ -n "${TERRARL_REPLAY_PATH:-}" ]]; then
  export TERRARL_SIM_EXTRA_STEPS=0
fi
export TERRARL_WORLD_NAME="${W_NAME:-luminite-det}"
export TERRARL_WIN_WIDTH="${WIN_W:-1280}"
export TERRARL_WIN_HEIGHT="${WIN_H:-720}"
export TERRARL_WORLD_SIZE="$W_SIZE"
export TERRARL_WORLD_DIFFICULTY="$W_DIFF"
export TERRARL_WORLD_EVIL="$W_EVIL"
export TERRARL_WORLD_SEED="$W_SEED"
export TERRARL_PLAYER_NAME="${P_NAME:-terra}"
export TERRARL_PLAYER_DIFFICULTY="$P_DIFF"
export TERRARL_EXIT_ON_ESC="$EXIT_ESC"
export TERRARL_RUN_DIR="$RUN_DIR"

log "run dir: $RUN_DIR"
log "world: name=$TERRARL_WORLD_NAME seed=${W_SEED:-random} size=$W_SIZE diff=$W_DIFF evil=$W_EVIL | player: ${P_NAME:-terra} (diff=$P_DIFF) | window ${TERRARL_WIN_WIDTH}x${TERRARL_WIN_HEIGHT}"

cd "$BIN_DIR"
# Run in background so the bash EXIT trap can fire (exec would replace bash).
dotnet tModLoader.dll -tmlsavedirectory "$RUN_DIR" &
DOTNET_PID=$!
wait "$DOTNET_PID" || true
