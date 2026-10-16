#!/usr/bin/env bash
# light-check.sh ORACLE_STATELOG REPLAY_STATELOG: the light-map gate for a
# recording with light.zst (scripts/light-check.py: streamed, byte compare
# first, then the first differing record). tape-replay.sh runs it after a
# finished replay that logged light at the oracle's light_log level.
exec uv run -q --offline --no-project --with zstandard --with numpy python "$(dirname "$0")/light-check.py" "$@"
