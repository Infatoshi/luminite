#!/usr/bin/env bash
# Build the client-mod tModLoader with the arena driver, in its own work dir
# (out/client-arena): the client lane's rebuild.sh, then LuminiteArena.cs
# and hooks.py on the copied LuminiteClient.cs, then an incremental build.
# Run on Tetra.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
export CLIENT_MOD_WORK=${CLIENT_MOD_WORK:-$repo/out/client-arena}
mkdir -p "$CLIENT_MOD_WORK/logs"
ter="$CLIENT_MOD_WORK/tml/src/tModLoader/Terraria"
# FAST=1: only LuminiteArena.cs changed (the copy is already hooked).
if [ -z "${FAST:-}" ]; then
    bash "$repo/cs/client-mod/rebuild.sh"
    python3 "$here/hooks.py" "$ter/LuminiteClient.cs"
fi
cp "$here/LuminiteArena.cs" "$ter/LuminiteArena.cs"
export PATH=/data/gamer-home-20260916/dotnet:$PATH DOTNET_ROOT=/data/gamer-home-20260916/dotnet
cd "$ter"
dotnet build -c Release -nologo -v q 2>&1 | tee "$CLIENT_MOD_WORK/logs/arena-build.log" | grep -E " error |Elapsed" | sort -u
! grep -q " error " "$CLIENT_MOD_WORK/logs/arena-build.log"
echo "built $CLIENT_MOD_WORK"
