# Mount.mounts rows (src/player/mount_data.inc) from the oracle's MountData,
# read off the state logs of the tbl-mount-N runs (one per mount type).
# Included from hellstone/Makefile via `include $(wildcard tables/*.mk)`.
# Re-extract the dump with `make tables-mount_data-extract` (needs the runs),
# regenerate with `make tables-mount_data-gen`, check with
# `make tables-mount_data-check`.

MOUNT_DATA_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_mount/mount_data.jsonl
MOUNT_DATA_RUNS ?= /home/infatoshi/dev/luminite/out/cs/statelog-dev/runs
MOUNT_DATA_STATELOG ?= ../scripts/statelog.py
MOUNT_DATA_GEN := tools/tables/gen_mount_data.py

ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := uv run --no-project python
endif

.PHONY: tables-mount_data-extract tables-mount_data-gen tables-mount_data-check

TABLE_CHECKS += tables-mount_data-check

tables-mount_data-extract: $(MOUNT_DATA_GEN) tools/tables/gen_common.py
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(MOUNT_DATA_GEN) --extract --runs $(MOUNT_DATA_RUNS) --statelog-tool $(MOUNT_DATA_STATELOG) --dump $(MOUNT_DATA_DUMP)

tables-mount_data-gen: $(MOUNT_DATA_GEN) tools/tables/gen_common.py
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(MOUNT_DATA_GEN) --dump $(MOUNT_DATA_DUMP)

tables-mount_data-check: $(MOUNT_DATA_GEN) tools/tables/gen_common.py
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(MOUNT_DATA_GEN) --dump $(MOUNT_DATA_DUMP) --check
