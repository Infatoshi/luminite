# World-update type-B gate. Included by tick.mk.

UPDATE_WORLD_TEST := $(OUT)/update_world_test
UPDATE_WORLD_TEST_ASAN := $(OUT)/update_world_test.asan
WORLD_UPDATE_CONFS := $(wildcard tick/confs/world-update/*.conf)

$(UPDATE_WORLD_TEST): tests/update_world_test.c $(TICK_DRIVER_LINK) \
		include/terraria/world/update_world.h include/terraria/tick_sim.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/update_world_test.c $(TICK_DRIVER_LINK) $(LDLIBS)

$(UPDATE_WORLD_TEST_ASAN): tests/update_world_test.c $(TICK_DRIVER_LINK) \
		include/terraria/world/update_world.h include/terraria/tick_sim.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) $(TICK_INC) -o $@ tests/update_world_test.c $(TICK_DRIVER_LINK) $(LDLIBS)

test-build: $(UPDATE_WORLD_TEST)

.PHONY: tick-accept-world-update

tick-accept-world-update: $(TICK_ACCEPT) $(UPDATE_WORLD_TEST)
	$(UPDATE_WORLD_TEST)
	@if [ -z "$(WORLD_UPDATE_CONFS)" ]; then \
		echo "FAIL no tick/confs/world-update/*.conf"; exit 2; \
	fi
	@for c in $(WORLD_UPDATE_CONFS); do \
		abs=$$(cd $$(dirname $$c) && pwd)/$$(basename $$c); \
		echo "tick-accept-world-update $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-update"
