#!/usr/bin/env bash
# Run training configs one after another on one GPU.
#   stardust/puffer/queue.sh GPU QUEUE_FILE
# Each line of QUEUE_FILE: RUN_NAME [--section.key=value ...]. Lines are
# read when the previous run ends, so the file can be appended to.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
gpu="$1"; q="$2"; n=0
while true; do
    line="$(sed -n "$((n + 1))p" "$q")"
    [ -z "$line" ] && break
    n=$((n + 1))
    case "$line" in \#*) continue ;; esac
    run="${line%% *}"; rest="${line#"$run"}"
    # shellcheck disable=SC2086
    "$here/train.sh" "$run" "$gpu" $rest 2>&1 | tail -2
done
