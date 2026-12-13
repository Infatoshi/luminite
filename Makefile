# Root command surface for Luminite (four tracked dirs: csrc/, oracle/, configs/, docs/).

.PHONY: all cli viewer pack-atlas nn test golden assets clean

TOWN_ARG := $(if $(TOWN_NAMES_JSON),TOWN_NAMES_JSON="$(TOWN_NAMES_JSON)",$(if $(wildcard out/Town.json),TOWN_NAMES_JSON="$(CURDIR)/out/Town.json",))

all: cli pack-atlas
	$(MAKE) -C csrc $(TOWN_ARG)

cli: out/bin/luminite

out/bin/luminite: csrc/cli/luminite.c
	@mkdir -p out/bin
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -o $@ $<
	@echo "built $@"

pack-atlas:
	$(MAKE) -C csrc pack-atlas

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
	rm -rf csrc/nn/build out/csrc/luminite_nn out/csrc/luminite_record out/csrc/merge_lbc out/bin/luminite
