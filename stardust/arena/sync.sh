#!/usr/bin/env bash
# Push stardust/ to the Tetra worktree without the generated headers
# (build.sh regenerates them there from the hellstone sources).
set -euo pipefail
here="$(cd "$(dirname "$0")/../.." && pwd)"
dest="${1:-tetra:dev/luminite-gpu}"
rsync -a --no-times --checksum --exclude arena_state.h --exclude arena_import.inc --exclude "arena_state_*.h" --exclude "arena_import_*.inc" --exclude arena_dev_gen.inc \
    --exclude arena_player_gen.inc --exclude gen_lift \
    --exclude __pycache__ "$here/stardust/" "$dest/stardust/"
# The env reuses tick_env.c (observation, actions, locomotion).
rsync -a --no-times --checksum "$here/hellstone/tests/tick_env.c" "$dest/hellstone/tests/tick_env.c"
