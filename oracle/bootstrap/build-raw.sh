#!/usr/bin/env bash
# Build the editable raw ILSpy Terraria source tree under cs/src.raw,
# stage macOS native libraries, apply dylib fixes, and launch it.
set -euo pipefail

REPO="$(cd "$(dirname "$0")" && pwd)"
GAME="${TERRARIA_GAME_DIR:-$HOME/Library/Application Support/Steam/steamapps/common/Terraria/Terraria.app/Contents/Resources}"

if [ -d "$HOME/.dotnet" ]; then
  export DOTNET_ROOT="$HOME/.dotnet"
  export PATH="$HOME/.dotnet:$HOME/.dotnet/tools:$PATH"
fi

cd "$REPO/src.raw"
dotnet build -c Release -nologo

OUT="$REPO/src.raw/bin/Release/net8.0"
ln -sfn "$GAME/Content" "$OUT/Content"
permissions_dll="$(find "$DOTNET_ROOT/sdk" -path '*/DotnetTools/dotnet-format/System.Security.Permissions.dll' -print -quit 2>/dev/null || true)"
if [ -n "$permissions_dll" ]; then
  cp "$permissions_dll" "$OUT/System.Security.Permissions.dll"
fi
mkdir -p "$OUT/Libraries"
rm -rf "$OUT/Libraries/Native"
cp -R "$GAME/Libraries/Native" "$OUT/Libraries/Native"
ln -sfn libFNA3D.0.dylib "$OUT/Libraries/Native/OSX/libFNA3D.dylib"
ln -sfn libFNA3D.0.dylib "$OUT/Libraries/Native/OSX/FNA3D.dylib"
ln -sfn libFAudio.0.dylib "$OUT/Libraries/Native/OSX/libFAudio.dylib"
ln -sfn libFAudio.0.dylib "$OUT/Libraries/Native/OSX/FAudio.dylib"
ln -sfn libSDL2-2.0.0.dylib "$OUT/Libraries/Native/OSX/libSDL2.dylib"
ln -sfn libSDL2-2.0.0.dylib "$OUT/Libraries/Native/OSX/SDL2.dylib"
chmod +x "$OUT/Terraria" 2>/dev/null || true

# macOS dylib post-processing, matching cs/build.sh.
if [ "$(uname)" = "Darwin" ]; then
  for f in "$OUT"/Libraries/Native/OSX/*.dylib; do
    base="$(basename "$f")"
    for ref in $(otool -L "$f" 2>/dev/null | awk '/@rpath/ {print $1}' | grep -v "^@rpath/$base$"); do
      install_name_tool -change "$ref" "${ref/@rpath/@loader_path}" "$f" 2>/dev/null || true
    done
  done
  install_name_tool -id @loader_path/libSDL2-2.0.0.dylib "$OUT"/Libraries/Native/OSX/libSDL2-2.0.0.dylib 2>/dev/null || true
  for f in "$OUT"/Libraries/Native/OSX/*.dylib; do
    codesign --force --sign - "$f" >/dev/null 2>&1 || true
  done
fi

cd "$OUT"
export DYLD_LIBRARY_PATH="$OUT/Libraries/Native/OSX${DYLD_LIBRARY_PATH:+:$DYLD_LIBRARY_PATH}"
exec ./Terraria "$@"
