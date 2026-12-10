#!/usr/bin/env bash
# cs/bootstrap.sh - decompile the local Steam Terraria via the tModLoader
# 1.4.4 pipeline and build it. Default: vanilla baseline. --strip: apply the
# strip patch series from oracle/bootstrap/strip/ (gitignored; lives in the private archive)
# and build the offline autoplay variant.
# Everything this produces under cs/ is gitignored. See SPEC.md (appendix "Bootstrap the oracle").

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TML_REPO="https://github.com/tModLoader/tModLoader.git"
TML_TAG="1.4.4"
TML_DIR="$ROOT/tModLoader"
DECOMPILED_FLAG="$TML_DIR/src/Terraria/Terraria/Terraria.csproj"
# The buildable Mac target is the tModLoader-augmented source tree (FNA-wired,
# project-refs). The src/Terraria csproj is Windows-only (EditBin etc).
TARGET_PROJ="$TML_DIR/src/tModLoader/Terraria/Terraria.csproj"
DOTNET_BREW_PATH="/opt/homebrew/opt/dotnet@8/bin"

MODE="vanilla"
if [[ "${1:-}" == "--strip" ]]; then
  MODE="strip"
fi

log() { printf "\033[1;36m[luminite]\033[0m %s\n" "$*"; }
fail() { printf "\033[1;31m[luminite ERROR]\033[0m %s\n" "$*" >&2; exit 1; }

# Preflight: dotnet 8, git, Terraria.exe
if ! command -v dotnet >/dev/null 2>&1; then
  if [[ -x "$DOTNET_BREW_PATH/dotnet" ]]; then
    export PATH="$DOTNET_BREW_PATH:$PATH"
    export DOTNET_ROOT="/opt/homebrew/opt/dotnet@8/libexec"
  else
    fail "dotnet not found. Install .NET SDK 8 and ensure dotnet is on PATH"
  fi
fi
dotnet --list-sdks | grep -q '^8\.' || fail ".NET 8 SDK not found"
command -v git >/dev/null 2>&1 || fail "git not found"

STEAM_DIR="$HOME/Library/Application Support/Steam/steamapps/common/Terraria/Terraria.app/Contents/Resources"
TERRARIA_EXE="$STEAM_DIR/Terraria.exe"
[[ -f "$TERRARIA_EXE" ]] || fail "Terraria.exe not found at $TERRARIA_EXE. Own and launch Terraria on Steam once."
log "Terraria.exe: $TERRARIA_EXE"

# Clone tModLoader pipeline (idempotent)
if [[ ! -d "$TML_DIR/.git" ]]; then
  log "cloning tModLoader@$TML_TAG"
  git clone --branch "$TML_TAG" --depth 1 "$TML_REPO" "$TML_DIR"
else
  log "tModLoader clone present, skipping"
fi

if [[ ! -f "$TML_DIR/.git/tml-setup-module-init.touch" ]]; then
  log "initializing FNA + other submodules (this can take a few minutes)"
  (cd "$TML_DIR" && git submodule update --init --recursive)
  touch "$TML_DIR/.git/tml-setup-module-init.touch"
else
  log "submodules already initialized"
fi

# Decompile (idempotent)
RAW_DECOMPILE="$TML_DIR/src/decompiled/Terraria/Terraria.csproj"
if [[ ! -f "$RAW_DECOMPILE" && -f "$DECOMPILED_FLAG" && -f "$TARGET_PROJ" ]]; then
  log "generated source present, skipping raw decompile"
elif [[ ! -f "$RAW_DECOMPILE" ]]; then
  log "decompiling vanilla Terraria"
  (cd "$TML_DIR" && ./setup-cli.sh decompile --no-prompts --plain-progress --terraria-steam-dir "$STEAM_DIR")
else
  log "raw decompile present, skipping"
fi

if [[ ! -f "$DECOMPILED_FLAG" ]]; then
  log "regenerating patched source (decompile -> src/Terraria, src/tModLoader)"
  (cd "$TML_DIR" && ./setup-cli.sh regen-source --no-prompts --plain-progress)
else
  log "patched source present at src/Terraria/, skipping"
fi

[[ -f "$TARGET_PROJ" ]] || fail "expected $TARGET_PROJ after decompile, missing"

# Apply strip patches (only in --strip mode). Patches carry decompiled
# context lines and live in the gitignored oracle/bootstrap/strip/ (source: private
# archive terra-rl/strip/).
PATCHES=()
STRIP_PREAPPLIED=0
if [[ "$MODE" == "strip" ]]; then
	shopt -s nullglob
	PATCHES=("$ROOT"/strip/*.patch)
  shopt -u nullglob
  if (( ${#PATCHES[@]} == 0 )); then
    fail "--strip requested but oracle/bootstrap/strip/ is empty (copy the series from the private archive)"
  fi
	# Later patches edit files created by earlier patches. Individual reverse
	# checks cannot identify that complete state. Use the final series marker.
	if grep -q "internal static class LuminiteWorldGenOracle" \
		"$TML_DIR/src/tModLoader/Terraria/LuminiteWorldGenOracle.cs" 2>/dev/null; then
		STRIP_PREAPPLIED=1
		log "strip series already applied, skipping patch phase"
	else
		log "applying ${#PATCHES[@]} strip patches"
		for patch in "${PATCHES[@]}"; do
			if (cd "$TML_DIR" && git apply --check "$patch" 2>/dev/null); then
				(cd "$TML_DIR" && git apply "$patch")
			elif (cd "$TML_DIR" && git apply --check -R "$patch" 2>/dev/null); then
				log "  skip (already applied): $(basename "$patch")"
			else
				# The series was generated with diff -ruN against a mid-series tree;
				# some hunks (0027 SocialAPI.cs) drifted and need patch(1) fuzz.
				# Never let patch(1) reverse an already-applied hunk.
				(cd "$TML_DIR" && patch --batch --forward -p1 --fuzz=3 < "$patch")
			fi
		done
	fi
fi

# Build
log "building $TARGET_PROJ (Release, mode=$MODE)"
dotnet build "$TARGET_PROJ" -c Release --nologo -v minimal /p:BuildTasksTaskFactory=

BIN_DIR="$TML_DIR/src/tModLoader/Terraria/bin/Release/net8.0"
ENTRY_DLL="$BIN_DIR/tModLoader.dll"
log "build done. Entry: $ENTRY_DLL"

# Symlink game assets from the Steam install (runtime requirement for
# rendering paths).
if [[ ! -e "$BIN_DIR/Content" && -e "$STEAM_DIR/Content" ]]; then
  log "symlinking Content from Steam install"
  ln -s "$STEAM_DIR/Content" "$BIN_DIR/Content"
fi

# Bake @loader_path rpath into FNA native dylibs so they find sibling libs
# (macOS hardened runtime ignores DYLD_LIBRARY_PATH).
NATIVE_DIR="$BIN_DIR/Libraries/Native/OSX"
if [[ -d "$NATIVE_DIR" ]]; then
  for lib in libFNA3D.0.dylib libFAudio.0.dylib libtheorafile.dylib; do
    if [[ -f "$NATIVE_DIR/$lib" ]] && ! otool -l "$NATIVE_DIR/$lib" | grep -q '@loader_path'; then
      install_name_tool -add_rpath @loader_path "$NATIVE_DIR/$lib" 2>/dev/null || true
    fi
  done
fi

log "launch with: cd \"$BIN_DIR\" && dotnet tModLoader.dll"
log "autoplay: oracle/bootstrap/play.sh (config: oracle/bootstrap/autoplay.yaml)"

# Reverse-apply strip patches to keep the tree clean for the next run
# (src/ is gitignored; patches re-apply cleanly next time).
if [[ "$MODE" == "strip" && "$STRIP_PREAPPLIED" == "0" ]] && (( ${#PATCHES[@]} > 0 )); then
  for (( i=${#PATCHES[@]}-1; i>=0; i-- )); do
    (cd "$TML_DIR" && git apply -R "${PATCHES[$i]}" 2>/dev/null || true)
  done
fi
