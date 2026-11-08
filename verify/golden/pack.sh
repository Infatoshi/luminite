#!/bin/bash
# pack.sh DATA_ROOT OUT_TAR RUN...: build the oracle golden set from a luminite
# data root (an out/ tree restored from cold storage: out/cs/statelog-dev and
# out/cs/tick). Reads only. Each RUN is an oracle run under statelog-dev/runs
# that starts from scen/base-v2/scenario. The tarball holds the start world,
# the action tapes, each run's oracle tape (per-tick RNG records, final
# checkpoint) and every tile chunk those checkpoints name that the chunk store
# still holds (missing-chunks.txt lists the rest; the replay compares digests,
# so it does not need them).
# The committed set was made with:
#   verify/golden/pack.sh out verify/golden/oracle-golden.tar.zst \
#       v2-play-abort-1024 v2-play-full-1024 v3-play-full-1024
set -eu
DATA=${1:?usage: pack.sh DATA_ROOT OUT_TAR RUN...}; OUTTAR=$2; shift 2
SL=$DATA/cs/statelog-dev; TK=$DATA/cs/tick
W=$(mktemp -d); D=$W/golden
mkdir -p "$D/scen/base-v2" "$D/tapes" "$D/runs" "$D/store"
cp -r "$SL/scen/base-v2/scenario" "$D/scen/base-v2/"
cp "$SL/scen/base-v2/store/"* "$D/store/"
for r in "$@"; do
  mkdir -p "$D/runs/$r"
  cp -r "$SL/runs/$r/tape" "$D/runs/$r/"
  rc=$SL/runs/$r/run.conf
  grep -q "^input = .*/statelog-dev/scen/base-v2/scenario$" "$rc" || { echo "FAIL $r does not start from base-v2"; exit 2; }
  t=$(sed -n 's/^tape = //p' "$rc"); t=$DATA/${t#*/out/}; tn=$(basename "$(dirname "$t")")--$(basename "$t")
  cp "$t" "$D/tapes/$tn"
  pu=$(sed -n 's/^player_update = //p' "$rc")
  printf '{"input":"scen/base-v2/scenario","tape":"tapes/%s","conf":{"player_update":"%s"}}\n' "$tn" "${pu:-abort}" > "$D/runs/$r/golden.json"
  # tile chunks named by the final checkpoint (the global store holds them)
  python3 -I -c 'import json,sys; [print(c["sha256"]) for c in json.load(open(sys.argv[1]))["tiles"]["chunks"]]' "$D/runs/$r/tape/final/manifest.json" | while read h; do
    [ -e "$D/store/$h" ] || { [ -e "$TK/store/$h" ] && cp "$TK/store/$h" "$D/store/" || echo "$r $h" >> "$D/missing-chunks.txt"; }
  done
done
# The oracle's JSON and world sections keep the absolute paths of the host
# that recorded them (they are inside the checkpoint digests); relocate.py
# points the paths the replay reads at the unpack directory.
tar -C "$W" -cf - golden | zstd -q -f -19 -T8 -o "$OUTTAR"
rm -rf "$W"
ls -la "$OUTTAR"
