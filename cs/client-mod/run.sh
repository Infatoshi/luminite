#!/usr/bin/env bash
# client-mod launcher. Usage:
#   run.sh NAME ORACLE_RUN [client_key=value ...]
# ORACLE_RUN: a run dir under out/cs/statelog-dev/runs (its run.conf is the tape conf;
# the client writes its own statelog). Writes runs/NAME/{client.conf,tape.conf,statelog,stdout.log}.
# Launcher env: BACKEND=llvmpipe (default, CPU) | nvegl (EGL_DEVICE, default 3; hold a GPU lease), TIMEOUT s.
S=$(cd "$(dirname "$0")" && pwd)  # sources: cs/client-mod in the repo
export S
set -euo pipefail
HERE=${CLIENT_MOD_WORK:-/home/infatoshi/dev/luminite/out/client-mod}  # work dir: tml copy, runs, logs
NAME=$1; ORUN=$2; shift 2
[[ "$ORUN" = /* ]] || ORUN=/home/infatoshi/dev/luminite/out/cs/statelog-dev/runs/$ORUN
BIN=$HERE/tml/src/tModLoader/Terraria/bin/Release/net8.0
export PATH=/home/infatoshi/.dotnet8:$PATH DOTNET_ROOT=/home/infatoshi/.dotnet8
RUN=$HERE/runs/$NAME
rm -rf "$RUN"; mkdir -p "$RUN/Players" "$RUN/Worlds" "$RUN/tmp"
grep -v -E "^(statelog|save_directory|rng_trace_gen) *=" "$ORUN/run.conf" > "$RUN/tape.conf"
echo "statelog = $RUN/statelog" >> "$RUN/tape.conf"
echo "save_directory = $RUN/save" >> "$RUN/tape.conf"
echo "rng_trace_gen = 1" >> "$RUN/tape.conf"
{ echo "tape_conf = $RUN/tape.conf"; for kv in "$@"; do echo "${kv/=/ = }"; done; } > "$RUN/client.conf"
W=1152 H=864
export TERRARL_AUTOPLAY=1 TERRARL_SIM_EXTRA_STEPS=0 TERRARL_EXIT_ON_ESC=0
export TERRARL_WORLD_NAME=lc TERRARL_WORLD_SIZE=1 TERRARL_WORLD_DIFFICULTY=0 TERRARL_WORLD_EVIL=0 TERRARL_WORLD_SEED=12345
# Generated bootstrap world, reused across launches (the tape restores its own
# checkpoint over it). Keyed on the world env and the client dll; WORLD_CACHE=0 regenerates.
if [[ ${WORLD_CACHE:-1} != 0 ]]; then
  mkdir -p "$HERE/cache"
  dll=$(sha256sum "$BIN/tModLoader.dll" | cut -c1-16)
  export TERRARL_WORLD_CACHE=$HERE/cache/lc-s$TERRARL_WORLD_SIZE-d$TERRARL_WORLD_DIFFICULTY-e$TERRARL_WORLD_EVIL-$TERRARL_WORLD_SEED-$dll.wld
else
  unset TERRARL_WORLD_CACHE
fi
export TERRARL_PLAYER_NAME=terra TERRARL_PLAYER_DIFFICULTY=0 TERRARL_RUN_DIR="$RUN"
export TERRARL_WIN_WIDTH=$W TERRARL_WIN_HEIGHT=$H RENDERBENCH_OUT="$RUN"
export FNA3D_FORCE_DRIVER=OpenGL SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-disk} SDL_DISKAUDIOFILE=$RUN/tmp/audio.fifo SDL_DISKAUDIODELAY=0
export RENDERBENCH_TERRARIA_DIR=/home/infatoshi/.steam/debian-installation/steamapps/common/Terraria
unset TERRARL_HEADLESS TERRARL_REPLAY_PATH RENDERBENCH || true
export TMPDIR=$RUN/tmp MONOMOD_HelperDropPath=$RUN/tmp
SECONDS=0
# SDL disk audio into a drained FIFO: a working audio device without sound hardware.
mkfifo "$RUN/tmp/audio.fifo"; (while cat "$RUN/tmp/audio.fifo" > /dev/null; do :; done) & DRAIN=$!
cd "$BIN"
set +e
ARGS=(dotnet tModLoader.dll -tmlsavedirectory "$RUN" -luminiteclient "$RUN/client.conf" ${LAUNCH_EXTRA:-})
case "${BACKEND:-llvmpipe}" in
  nvegl)  # SDL offscreen + NVIDIA EGL; hold an overnight-compute GPU lease
    export SDL_VIDEODRIVER=offscreen SDL_HINT_EGL_DEVICE=${EGL_DEVICE:-3}
    export __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/10_nvidia.json
    timeout ${TIMEOUT:-1800} "${ARGS[@]}" > "$RUN/stdout.log" 2>&1 & ;;
  llvmpipe)  # Xvfb + Mesa llvmpipe, CPU only
    export LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe __GLX_VENDOR_LIBRARY_NAME=mesa LP_NUM_THREADS=${LP_NUM_THREADS:-4}
    # GL draws as no-ops (Mesa GALLIUM_NOOP): the C# draw code still runs, only
    # rasterisation is skipped (256 ticks 10.7 s -> 4.4 s, same verdicts). A run
    # that takes screenshots (shots=...) draws for real; GALLIUM_NOOP=0 forces it.
    noop=1; for kv in "$@"; do case $kv in shots=*) noop=0 ;; esac; done
    export GALLIUM_NOOP=${GALLIUM_NOOP:-$noop}
    timeout ${TIMEOUT:-1800} xvfb-run -a -s "-screen 0 ${W}x${H}x24 +extension GLX" "${ARGS[@]}" > "$RUN/stdout.log" 2>&1 & ;;
esac
PID=$!
# A fatal engine error opens a message box and hangs; kill the run then.
while kill -0 $PID 2>/dev/null; do
  if grep -q "Main engine crash" "$RUN/stdout.log" 2>/dev/null; then
    echo "FATAL engine crash" >> "$RUN/DONE"; pkill -9 -f "[l]uminiteclient $RUN/" ; break
  fi
  sleep 2
done
wait $PID
rc=$?
pkill -P $DRAIN 2>/dev/null; kill $DRAIN 2>/dev/null
echo "exit $rc wall ${SECONDS}s" | tee -a "$RUN/stdout.log"
exit $rc
