# TileObjectData rows (oracle strip 0101 dump).
# Included from hellstone/Makefile via `include $(wildcard tables/*.mk)`.
# src/tables/tile_object_data.c and its header are committed; regenerate with
# `make tables-tile_object_data-gen`, check staleness with
# `make tables-tile_object_data-check`.

TILE_OBJECT_DATA_DUMP ?= /home/infatoshi/dev/luminite/out/cs/tables/dump_tile_object/tile_object_data.jsonl
TILE_OBJECT_DATA_GEN := tools/tables/gen_tile_object_data.py

ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := uv run --no-project python
endif

.PHONY: tables-tile_object_data-gen tables-tile_object_data-check

TABLE_CHECKS += tables-tile_object_data-check

tables-tile_object_data-gen: $(TILE_OBJECT_DATA_GEN) tools/tables/gen_common.py
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(TILE_OBJECT_DATA_GEN) --dump $(TILE_OBJECT_DATA_DUMP)

tables-tile_object_data-check: $(TILE_OBJECT_DATA_GEN) tools/tables/gen_common.py
	PYTHONDONTWRITEBYTECODE=1 $(UV_PYTHON) $(TILE_OBJECT_DATA_GEN) --dump $(TILE_OBJECT_DATA_DUMP) --check
