# Mount.mounts rows (sim/player/mount_data.inc) from the oracle's MountData,
# read off the state logs of the tbl-mount-N runs (one per mount type).
# Included from hellstone/Makefile via `include $(wildcard tables/*.mk)`.
# Re-extract the dump with `make tables-mount_data-extract` (needs the runs),
# regenerate with `make tables-mount_data-gen`, check with
# `make tables-mount_data-check`.

MOUNT_DATA_DUMP ?= $(LUMINITE_ROOT)/out/cs/tables/dump_mount/mount_data.jsonl
MOUNT_DATA_OUT := sim/player/mount_data.inc

.PHONY: tables-mount_data-gen tables-mount_data-check

TABLE_CHECKS += tables-mount_data-check

tables-mount_data-gen: $(GEN_SMALL_TABLES)
	$(GEN_SMALL_TABLES) mount-data --dump $(MOUNT_DATA_DUMP) --out $(MOUNT_DATA_OUT)

tables-mount_data-check: $(GEN_SMALL_TABLES)
	$(GEN_SMALL_TABLES) mount-data --dump $(MOUNT_DATA_DUMP) --out $(MOUNT_DATA_OUT) --check
