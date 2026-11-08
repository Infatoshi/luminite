#!/usr/bin/env bash
set -u

run_dir=$1
worker=$2
snapshot=$run_dir/snapshots/$worker
prompt=$run_dir/prompts/$worker.txt
log=$run_dir/logs/$worker.log
heartbeat=$run_dir/status/$worker.heartbeat
status=$run_dir/status/$worker.status

cd "$snapshot" || exit 111

heartbeat_loop() {
    while true; do
        date -u +%Y-%m-%dT%H:%M:%SZ > "$heartbeat"
        sleep 5
    done
}

heartbeat_loop &
heartbeat_pid=$!

grok --always-approve -m grok-4.6 --reasoning-effort xhigh --prompt-file "$prompt" > "$log" 2>&1
rc=$?

kill "$heartbeat_pid" 2>/dev/null || true
wait "$heartbeat_pid" 2>/dev/null || true
date -u +%Y-%m-%dT%H:%M:%SZ > "$heartbeat"
printf '%s\n' "$rc" > "$status"
exit "$rc"
