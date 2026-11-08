#!/usr/bin/env bash
set -u

lane="$1"
prompt="$2"
evidence="$lane/out/grok"
mkdir -p "$evidence"
mkdir -p "$lane/out/tmp"
export TMPDIR="$lane/out/tmp"
date -u +%Y-%m-%dT%H:%M:%SZ > "$evidence/started_at.txt"
cd "$lane" || exit 97
CMUX_GROK_HOOKS_DISABLED=1 nice -n 10 grok \
  --always-approve \
  -m grok-4.6 \
  --reasoning-effort xhigh \
  --prompt-file "$prompt" \
  > "$evidence/stdout.log" \
  2> "$evidence/stderr.log"
status=$?
printf '%s\n' "$status" > "$evidence/exit.code"
date -u +%Y-%m-%dT%H:%M:%SZ > "$evidence/finished_at.txt"
exit "$status"
