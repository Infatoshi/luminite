#!/usr/bin/env bash
# Rebuild the client-mod tModLoader copy from the live oracle tree (strip 0083 installed):
# fresh source copy, strip 0003 (audio) reverted, render-bench patches (apply.py, apply2.py, apply3.py), client-mod
# patches (apply_client.py + LuminiteClient.cs), Release build. About 20 s.
S=$(cd "$(dirname "$0")" && pwd)  # sources: oracle/bootstrap/client-mod in the repo
export S
# The patchers carry decompiled anchor lines: private, like the strip patches
# (gitignored oracle/bootstrap/strip/client-mod, mirrored to the Mac's oracle/bootstrap/strip).
P=${CLIENT_MOD_PRIVATE:-${LUMINITE_ROOT:-$HOME/dev/luminite}/oracle/bootstrap/strip/client-mod}
export CLIENT_MOD_SRC=$S
set -euo pipefail
HERE=${CLIENT_MOD_WORK:-${LUMINITE_ROOT:-$HOME/dev/luminite}/out/client-mod}  # work dir: tml copy, runs, logs
SRC=${SRC:-${LUMINITE_ROOT:-$HOME/dev/luminite}/oracle/decompiled}  # live oracle tree (strip 0083 installed)
export PATH=$HOME/.dotnet8:$PATH DOTNET_ROOT=$HOME/.dotnet8
# --no-times --checksum: a changed source file gets a fresh mtime in the copy,
# so the incremental build (obj/ is kept) cannot think it is up to date.
rsync -rlpD --no-times --checksum --delete --exclude obj/ --exclude bin/ "$SRC/" "$HERE/tml/"
# A real client has audio: undo strip 0003 (IsAudioSupported = false, PlaySound no-op).
patch -s -R -p1 -d "$HERE/tml" < ${LUMINITE_ROOT:-$HOME/dev/luminite}/oracle/bootstrap/strip/0003-audio.patch
python3 "$P/apply.py" "$HERE/tml"
python3 "$P/apply2.py" "$HERE/tml"
python3 "$P/apply3.py" "$HERE/tml"
python3 "$P/apply_client.py" "$HERE/tml" "$S/LuminiteClient.cs"
cd "$HERE/tml/src/tModLoader/Terraria"
dotnet build -c Release -nologo -v q 2>&1 | tee "$HERE/logs/build.log" | grep -E " error |Elapsed" | sort -u
! grep -q " error " "$HERE/logs/build.log"
