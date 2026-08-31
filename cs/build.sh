#!/usr/bin/env bash
# Build the editable Terraria source tree under cs/src, apply macOS dylib fixes,
# and launch the game. Run from anywhere; the script resolves its own paths.
#
#   ~/terraria.c/cs/build.sh
set -euo pipefail

REPO="$(cd "$(dirname "$0")" && pwd)"
GAME="${TERRARIA_GAME_DIR:-$HOME/Library/Application Support/Steam/steamapps/common/Terraria/Terraria.app/Contents/Resources}"

if [ -d "$HOME/.dotnet" ]; then
  export DOTNET_ROOT="$HOME/.dotnet"
  export PATH="$HOME/.dotnet:$HOME/.dotnet/tools:$PATH"
fi

cd "$REPO/src/Terraria"
dotnet build -c Release -nologo

OUT="$REPO/src/Terraria/bin/Release/net8.0"
ln -sfn "$GAME/Content" "$OUT/Content"
chmod +x "$OUT/TerrariaRelease" 2>/dev/null || true

# macOS dylib post-processing (idempotent):
#  1. Rewrite @rpath/libX -> @loader_path/libX in each dylib so loading is independent of
#     any Homebrew SDL2 on dyld's search path.
#  2. Set libSDL2's install ID to a leaf-style @loader_path so name-based dlopen lookups
#     match our preloaded copy (its default @rpath/SDL2.framework ID does not).
#  3. Re-sign ad-hoc; install_name_tool invalidates signatures and the Hardened Runtime
#     kills unsigned dylibs at load.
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
exec ./TerrariaRelease
