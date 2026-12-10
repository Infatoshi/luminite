# Root command surface for Luminite (four tracked dirs: csrc/, oracle/, configs/, docs/).

.PHONY: all cli viewer nn test golden assets clean

TOWN_ARG := $(if $(TOWN_NAMES_JSON),TOWN_NAMES_JSON="$(TOWN_NAMES_JSON)",$(if $(wildcard out/Town.json),TOWN_NAMES_JSON="$(CURDIR)/out/Town.json",))

all: cli
	$(MAKE) -C csrc $(TOWN_ARG)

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
		'exec "$$PY" "$$ROOT/csrc/cli/luminite_cli.py" "$$@"' \
		> out/bin/luminite
	@chmod +x out/bin/luminite
	@echo "built out/bin/luminite"

# Modular renderer + viewer (pass WITH_SDL=1 WITH_UI=1 WITH_F3=1 for interactive build).
viewer:
	$(MAKE) -C csrc $(TOWN_ARG) viewer \
		WITH_UI=$(or $(WITH_UI),0) \
		WITH_F3=$(or $(WITH_F3),0) \
		WITH_SDL=$(or $(WITH_SDL),0)

# Build libluminite_env.so and the C/CUDA RL trainer inside csrc/nn/.
nn:
	$(MAKE) -C csrc $(TOWN_ARG) mt-env-lib
	bash csrc/nn/build_trainer.sh

test:
	oracle/golden/testdata.sh
	$(MAKE) -C csrc $(TOWN_ARG) test
	$(MAKE) -C oracle test
	oracle/golden/run.sh
	oracle/golden/progression.sh

golden:
	oracle/golden/run.sh

assets:
	$(MAKE) -C oracle/bootstrap assets TERRARIA_CONTENT="$(TERRARIA_CONTENT)"

clean:
	$(MAKE) -C csrc clean
	rm -rf csrc/nn/build csrc/nn/_C*.so csrc/nn/bc out/bin/luminite
