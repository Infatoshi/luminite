# Root command surface. Forwards to owners. See SPEC.md.

.PHONY: all cli train-build test golden assets clean

TOWN_ARG := $(if $(TOWN_NAMES_JSON),TOWN_NAMES_JSON="$(TOWN_NAMES_JSON)",$(if $(wildcard out/Town.json),TOWN_NAMES_JSON="$(CURDIR)/out/Town.json",))

all: cli
	$(MAKE) -C hellstone $(TOWN_ARG)

# Build the unified top-level CLI launcher (out/bin/luminite).
cli:
	@mkdir -p out/bin
	@printf '%s\n' \
		'#!/usr/bin/env bash' \
		'set -euo pipefail' \
		'ROOT="$$(cd "$$(dirname "$$0")/../.." && pwd)"' \
		'PY=""' \
		'if [ -n "$${PYTHON_BIN:-}" ] && [ -x "$$PYTHON_BIN" ]; then' \
		'    PY="$$PYTHON_BIN"' \
		'elif [ -x "$$ROOT/.venv/bin/python" ]; then' \
		'    PY="$$ROOT/.venv/bin/python"' \
		'else' \
		'    CG="$$(git -C "$$ROOT" rev-parse --git-common-dir 2>/dev/null || true)"' \
		'    if [ -n "$$CG" ]; then' \
		'        case "$$CG" in /*) PR="$$(dirname "$$CG")" ;; *) PR="$$(cd "$$ROOT/$$CG/.." 2>/dev/null && pwd || true)" ;; esac' \
		'        [ -n "$$PR" ] && [ -x "$$PR/.venv/bin/python" ] && PY="$$PR/.venv/bin/python"' \
		'    fi' \
		'fi' \
		'if [ -z "$$PY" ]; then PY="$$(command -v python3)"; fi' \
		'exec "$$PY" "$$ROOT/tools/luminite_cli.py" "$$@"' \
		> out/bin/luminite
	@chmod +x out/bin/luminite
	@echo "built out/bin/luminite"

# Build libhellstone_env.so and the self-contained native C/CUDA trainer inside train/.
train-build:
	$(MAKE) -C hellstone $(TOWN_ARG) mt-env-lib
	bash train/build_trainer.sh

# Native tests plus the oracle golden replay. Must finish under 180s.
# testdata.sh first unpacks the small oracle inputs the tests read into out/
# (it never overwrites a restored data root).
test:
	verify/golden/testdata.sh
	$(MAKE) -C hellstone $(TOWN_ARG) test
	$(MAKE) -C verify test
	verify/golden/run.sh
	verify/golden/progression.sh

# Replay the committed oracle runs (verify/golden) with the native tick.
golden:
	verify/golden/run.sh

assets:
	$(MAKE) -C cs assets TERRARIA_CONTENT="$(TERRARIA_CONTENT)"

clean:
	$(MAKE) -C hellstone clean
	rm -rf train/build train/_C*.so train/bc out/bin/luminite
