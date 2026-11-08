#!/bin/bash
# wg-conf.sh WORLD PASS [OUTDIR]: print the path of an accept conf for pass PASS -> PASS+1 of WORLD
# (standard, p2-crimson, p2-drunk, p2-large, p2-medium, p2-secret, p2-worthy), oracle identity read
# from the world's own b000 manifest. Use: make -C hellstone accept-fast ACCEPT_CONF=$(wg-conf.sh W P)
W=${1:?world}; p=${2:?pass}; D=${3:-$HOME/luminite-anvil/scratch/wg/$W}
B=/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/$W
q=$((p+1)); P=$(printf %03d $p); Q=$(printf %03d $q); mkdir -p "$D"
read -r bin src sch < <(python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); i=d["identity"]; print(i["oracle_binary_sha256"], i["oracle_source_sha256"], d["schema_sha256"])' "$B/capture-a/b000/manifest.json")
{
  echo "pass.start = $p"; echo "pass.end = $q"
  echo "fixture.boundary_0 = $B/capture-a/b000"
  [ "$p" != 0 ] && echo "fixture.boundary_$p = $B/capture-a/b$P"
  echo "fixture.boundary_$q = $B/capture-a/b$Q"
  echo "oracle.binary_sha256 = $bin"; echo "oracle.source_sha256 = $src"; echo "oracle.schema_sha256 = $sch"
  echo "oracle.rng_sidecar = $B/sidecars-a/p$P.json"
} > "$D/pass$P.conf"
echo "$D/pass$P.conf"
