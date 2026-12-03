#!/usr/bin/env bash
# gen-worldbank.sh - Generate and verify a multi-seed Terraria scenario bank.
#
# Creates train/s<SEED>/scenario and holdout/s<SEED>/scenario under --out,
# writes train.txt, holdout.txt, and manifest.tsv, and verifies every world
# with progression_smoke, test_prog_actions, and 512 random ticks in tick_env.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

TRAIN_START=1
TRAIN_COUNT=32
HOLDOUT_START=10001
HOLDOUT_COUNT=8
OUT="/home/infatoshi/dev/luminite/out/worldbank"
JOBS=8
FORCE=0

BIN_DIR="/home/infatoshi/dev/luminite/out/hellstone"
TOWN_NAMES_JSON="/home/infatoshi/dev/luminite/out/Town.json"
TEMPLATE="/home/infatoshi/dev/luminite/out/golden/golden/scen/base-v2/scenario"

usage() {
    cat <<EOF
usage: $(basename "$0") [options]
  --train-start N     First train seed (default: $TRAIN_START)
  --train-count N     Number of train worlds (default: $TRAIN_COUNT)
  --holdout-start N   First holdout seed (default: $HOLDOUT_START)
  --holdout-count N   Number of holdout worlds (default: $HOLDOUT_COUNT)
  --out DIR           Output worldbank directory (default: $OUT)
  --jobs N            Parallel worker count (default: $JOBS)
  --force             Regenerate scenarios even if already present
  -h, --help          Show this help
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --train-start)   TRAIN_START="$2"; shift 2 ;;
        --train-count)   TRAIN_COUNT="$2"; shift 2 ;;
        --holdout-start) HOLDOUT_START="$2"; shift 2 ;;
        --holdout-count) HOLDOUT_COUNT="$2"; shift 2 ;;
        --out)           OUT="$2"; shift 2 ;;
        --jobs)          JOBS="$2"; shift 2 ;;
        --force)         FORCE=1; shift ;;
        -h|--help)       usage; exit 0 ;;
        *)               echo "Unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

ensure_binaries() {
    local missing=()
    for b in worldgen_scen progression_smoke test_prog_actions tick_env; do
        if [[ ! -x "$BIN_DIR/$b" ]]; then
            missing+=("$b")
        fi
    done
    if [[ ${#missing[@]} -gt 0 ]]; then
        echo "Building missing binaries (${missing[*]})..."
        if [[ ! -f "$TOWN_NAMES_JSON" ]]; then
            echo "ERROR: TOWN_NAMES_JSON not found at $TOWN_NAMES_JSON" >&2
            exit 1
        fi
        make -C "$REPO_ROOT/hellstone" -j"$JOBS" TOWN_NAMES_JSON="$TOWN_NAMES_JSON" \
            worldgen-scen progression-smoke test-prog-actions tick-env
    fi
    if [[ ! -d "$TEMPLATE" ]]; then
        echo "ERROR: template scenario not found at $TEMPLATE" >&2
        exit 1
    fi
}

process_one() {
    local split="$1"
    local seed="$2"
    local world_dir="$OUT/$split/s$seed"
    local scen_dir="$world_dir/scenario"
    local row_file="$OUT/.tmp/${split}_s${seed}.tsv"
    local log_dir="$OUT/.tmp/logs"
    local wg_log="$log_dir/${split}_s${seed}_wg.log"
    local smoke_log="$log_dir/${split}_s${seed}_smoke.log"
    local prog_log="$log_dir/${split}_s${seed}_prog.log"

    mkdir -p "$OUT/$split" "$log_dir"

    local spawn_x="0"
    local spawn_y="0"
    local gen_s="0.00"

    if [[ "$FORCE" -eq 1 || ! -f "$scen_dir/manifest.json" ]]; then
        rm -rf "$world_dir"
        if ! nice -n 10 "$BIN_DIR/worldgen_scen" \
                --template "$TEMPLATE" \
                --seed "$seed" \
                --out "$world_dir" >"$wg_log" 2>&1; then
            echo "FAIL worldgen $split s$seed (see $wg_log)" >&2
            return 1
        fi
        local spawn_pair
        spawn_pair=$(sed -n 's/.*spawn=(\([0-9-]*\),\([0-9-]*\)).*/\1 \2/p' "$wg_log" | head -n 1)
        if [[ -n "$spawn_pair" ]]; then
            spawn_x="${spawn_pair%% *}"
            spawn_y="${spawn_pair##* }"
        fi
        local parsed_s
        parsed_s=$(sed -n 's/.*total_wall_s=\([0-9.]*\).*/\1/p' "$wg_log" | tail -n 1)
        if [[ -n "$parsed_s" ]]; then
            gen_s="$parsed_s"
        fi
    fi

    local smoke_pass=0
    if nice -n 10 "$BIN_DIR/progression_smoke" --scen "$scen_dir" >"$smoke_log" 2>&1; then
        smoke_pass=1
    fi
    if [[ "$spawn_x" == "0" && "$spawn_y" == "0" ]]; then
        local smoke_spawn
        smoke_spawn=$(sed -n 's/.*spawn (\([0-9-]*\),\([0-9-]*\)).*/\1 \2/p' "$smoke_log" | head -n 1)
        if [[ -n "$smoke_spawn" ]]; then
            spawn_x="${smoke_spawn%% *}"
            spawn_y="${smoke_spawn##* }"
        fi
    fi

    local prog_act_pass=0
    local prog_act_ticks="0"
    local milestones_hex="0x000"
    if nice -n 10 "$BIN_DIR/test_prog_actions" --base "$scen_dir" --s2 "$scen_dir" >"$prog_log" 2>&1; then
        prog_act_pass=1
    fi
    local scen_line
    scen_line=$(grep '^SCEN ' "$prog_log" | tail -n 1 || true)
    if [[ -n "$scen_line" ]]; then
        prog_act_ticks=$(echo "$scen_line" | sed -n 's/.*ticks=\([0-9]*\).*/\1/p')
        milestones_hex=$(echo "$scen_line" | sed -n 's/.*milestones=\(0x[0-9a-fA-F]*\).*/\1/p')
        prog_act_ticks="${prog_act_ticks:-0}"
        milestones_hex="${milestones_hex:-0x000}"
    fi

    local tick_env_errs=0
    local shm_path="/dev/shm/h5_wb_${split}_s${seed}_$$"
    tick_env_errs=$(nice -n 10 python3 - "$BIN_DIR/tick_env" "$REPO_ROOT/stardust/train" "$scen_dir" "$shm_path" "$seed" <<'PYEOF'
import os, sys, numpy as np
binary, train_dir, scen_dir, shm, seed = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5])
sys.path.insert(0, train_dir)
from envclient import TickEnv
errs = 0
env = None
try:
    env = TickEnv(binary, 1, shm, frame_skip=4, max_steps=128, seed=seed, extra_args=["--input", scen_dir], groups=1)
    idx = np.array([0])
    rng = np.random.default_rng(seed)
    for _ in range(128):
        act = rng.integers(0, 3, size=(1, env.act_dim), dtype=np.int32)
        env.send(idx, act)
        env.recv(idx)
        errs += int(env.err[0] != 0)
except Exception as e:
    sys.stderr.write(f"tick_env error on {scen_dir}: {e}\n")
    errs = -1
finally:
    if env is not None:
        try:
            env.close()
        except Exception:
            pass
    for p in (shm, shm + ".log"):
        if os.path.exists(p):
            os.unlink(p)
print(errs)
PYEOF
    )

    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$seed" "$split" "$spawn_x" "$spawn_y" "$gen_s" \
        "$smoke_pass" "$prog_act_pass" "$prog_act_ticks" "$milestones_hex" "$tick_env_errs" \
        > "$row_file"

    echo "DONE $split s$seed spawn=($spawn_x,$spawn_y) gen_s=$gen_s smoke=$smoke_pass prog=$prog_act_pass($milestones_hex@$prog_act_ticks) tick_errs=$tick_env_errs"
}

export -f process_one
export OUT FORCE BIN_DIR TEMPLATE REPO_ROOT

ensure_binaries

mkdir -p "$OUT/.tmp"
rm -rf /tmp/h5_test_s1

t_start=$(date +%s)

# Build job list: "<split> <seed>"
job_list="$OUT/.tmp/jobs.txt"
: > "$job_list"
for ((s = TRAIN_START; s < TRAIN_START + TRAIN_COUNT; s++)); do
    printf 'train %d\n' "$s" >> "$job_list"
done
for ((s = HOLDOUT_START; s < HOLDOUT_START + HOLDOUT_COUNT; s++)); do
    printf 'holdout %d\n' "$s" >> "$job_list"
done

total_worlds=$((TRAIN_COUNT + HOLDOUT_COUNT))
echo "Generating and verifying $total_worlds worlds (train=$TRAIN_COUNT, holdout=$HOLDOUT_COUNT) with jobs=$JOBS into $OUT..."

xargs -P "$JOBS" -n 2 bash -c 'process_one "$1" "$2"' _ < "$job_list"

t_end=$(date +%s)
wall_s=$((t_end - t_start))

# Write train.txt, holdout.txt, and manifest.tsv in deterministic seed order
train_txt="$OUT/train.txt"
holdout_txt="$OUT/holdout.txt"
manifest_tsv="$OUT/manifest.tsv"

: > "$train_txt"
: > "$holdout_txt"
printf 'seed\tsplit\tspawn_x\tspawn_y\tgen_s\tsmoke_pass\tprog_act_pass\tprog_act_ticks\tmilestones_hex\ttick_env_512_errs\n' > "$manifest_tsv"

train_smoke_pass=0
holdout_smoke_pass=0
prog_pass=0
tick_ok=0

for ((s = TRAIN_START; s < TRAIN_START + TRAIN_COUNT; s++)); do
    echo "$OUT/train/s$s/scenario" >> "$train_txt"
    row_file="$OUT/.tmp/train_s${s}.tsv"
    cat "$row_file" >> "$manifest_tsv"
    IFS=$'\t' read -r _ _ _ _ _ sp pap _ _ te < "$row_file"
    ((train_smoke_pass += sp)) || true
    ((prog_pass += pap)) || true
    if [[ "$te" == "0" ]]; then ((tick_ok += 1)) || true; fi
done

for ((s = HOLDOUT_START; s < HOLDOUT_START + HOLDOUT_COUNT; s++)); do
    echo "$OUT/holdout/s$s/scenario" >> "$holdout_txt"
    row_file="$OUT/.tmp/holdout_s${s}.tsv"
    cat "$row_file" >> "$manifest_tsv"
    IFS=$'\t' read -r _ _ _ _ _ sp pap _ _ te < "$row_file"
    ((holdout_smoke_pass += sp)) || true
    ((prog_pass += pap)) || true
    if [[ "$te" == "0" ]]; then ((tick_ok += 1)) || true; fi
done

rm -rf "$OUT/.tmp"

disk_size=$(du -sh "$OUT" | awk '{print $1}')
echo "WORLDBANK COMPLETE in ${wall_s}s | disk=$disk_size | train_smoke=$train_smoke_pass/$TRAIN_COUNT | holdout_smoke=$holdout_smoke_pass/$HOLDOUT_COUNT | prog_act=$prog_pass/$total_worlds | tick_env_ok=$tick_ok/$total_worlds"

if [[ "$tick_ok" -ne "$total_worlds" ]]; then
    echo "ERROR: one or more worlds failed tick_env 512-tick verification" >&2
    exit 1
fi
