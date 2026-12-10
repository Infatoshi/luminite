#!/usr/bin/env bash
# testdata.sh [pack DATA_REPO]: the oracle inputs `make test` reads.
#
# With no argument, unpack testdata.tar.zst into the repo's out/ tree,
# skipping any file that already exists (a restored cold-storage data root
# wins). With `pack DATA_REPO`, rebuild the tarball from a checkout whose
# out/ holds the full oracle data.
#
# Contents (2.3 MB compressed): the oracle table dumps the generators and
# table checks read (out/cs/tables/dump_*), the tick schema (schema-v3), the
# tick codec selftest checkpoints, the worldgen schema and boundary b000, and
# the asset metadata table (dimensions and frame counts, no assets).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
tar_path=$here/testdata.tar.zst
paths=(
	out/cs/tables/dump_entities out/cs/tables/dump_world
	out/cs/tables/dump_world_0098 out/cs/tables/dump_mount
	out/cs/tables/dump_tile_object
	out/cs/tick/schema-v3 out/cs/tick/selftest-tick_codec
	out/cs/schema-v2-20260827/schema-a/schema
	out/cs/schema-v2-20260827/standard/capture-a/b000
	out/hellstone/assets/asset_meta.bin out/hellstone/assets/asset_meta.jsonl
	out/agents/autopilot/runs/worldgen-pass20-recovery4-v1-20260829/jobs/pass20_recovery4_import/attempt-1/validator-output/trace-a/trace/tile_merge_rows.json
	out/agents/autopilot/runs/worldgen-pass20-recovery4-v1-20260829/jobs/pass20_recovery4_import/attempt-1/validator-output/trace-b/trace/tile_merge_rows.json
)
# The standard small world's oracle worldgen capture: all 108 pass
# boundaries, the RNG sidecars and the tile chunk store, plus constant-seed
# boundaries b015 and b016 with their store (about 62 MB compressed,
# split in parts under GitHub's file limit). The worldgen tests read it.
wg=out/cs/schema-v2-20260827/standard
wc=out/cs/schema-v2-20260827/constant
wg_paths=("$wg/capture-a" "$wg/sidecars-a" "$wg/store" "$wc/capture-c/b015" "$wc/capture-c/b016" "$wc/store")
pack() { # name paths...
	local name=$1; shift
	rm -f "$here/$name".tar.zst*
	(cd "$src" && tar --sort=name --owner=0 --group=0 --numeric-owner --mtime=2026-10-21 -chf - "$@") \
		| zstd -q -19 -T8 | split -b 40M -d -a 2 - "$here/$name.tar.zst.part"
}
if [ "${1:-}" = pack ]; then
	src=${2:?usage: testdata.sh pack DATA_REPO}
	# tile chunks the codec selftest checkpoints name (global tick store)
	mapfile -t chunks < <(cd "$src" && cat out/cs/tick/selftest-tick_codec/*/manifest.json \
		| grep -o '"sha256":"[0-9a-f]\{64\}"' | cut -d'"' -f4 | sort -u \
		| while read -r h; do [ -e "out/cs/tick/store/$h" ] && echo "out/cs/tick/store/$h"; done)
	pack testdata "${paths[@]}" "${chunks[@]}"
	pack worldgen-standard "${wg_paths[@]}"
	(cd "$here" && sha256sum oracle-golden.tar.zst testdata.tar.zst.part* worldgen-standard.tar.zst.part* > SHA256SUMS)
	ls -la "$here"
	exit 0
fi
(cd "$here" && sha256sum -c --quiet SHA256SUMS)
for name in testdata worldgen-standard; do
	cat "$here/$name".tar.zst.part* | zstd -dc | tar -C "$root" --skip-old-files --keep-directory-symlink -xf -
done
python3 -I "$here/relocate_stores.py" "$root" out/cs/schema-v2-20260827 out/cs/tick/selftest-tick_codec > /dev/null
