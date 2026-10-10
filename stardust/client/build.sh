#!/usr/bin/env bash
# Build the client-mod tModLoader with the arena driver, in its own work dir
# (out/client-arena): the client lane's rebuild.sh, then LuminiteArena.cs
# and hooks.py on the copied LuminiteClient.cs and Main.cs, then an
# incremental build.
# Run on Tetra.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
export CLIENT_MOD_WORK=${CLIENT_MOD_WORK:-$repo/out/client-arena}
mkdir -p "$CLIENT_MOD_WORK/logs"
ter="$CLIENT_MOD_WORK/tml/src/tModLoader/Terraria"
# FAST=1: only LuminiteArena.cs changed (the copy is already hooked).
if [ -z "${FAST:-}" ]; then
    # CLIENT_MOD_DIR: another tree's client mod (e.g. a lane ahead of
    # statelog on the oracle's client patches); default this tree's.
    bash "${CLIENT_MOD_DIR:-$repo/cs/client-mod}/rebuild.sh"
    python3 "$here/hooks.py" "$ter"
fi
cp "$here/LuminiteArena.cs" "$ter/LuminiteArena.cs"
export PATH=/home/infatoshi/.dotnet8:$PATH DOTNET_ROOT=/home/infatoshi/.dotnet8
cd "$ter"
dotnet build -c Release -nologo -v q 2>&1 | tee "$CLIENT_MOD_WORK/logs/arena-build.log" | grep -E " error |Elapsed" | sort -u
! grep -q " error " "$CLIENT_MOD_WORK/logs/arena-build.log"
echo "built $CLIENT_MOD_WORK"
