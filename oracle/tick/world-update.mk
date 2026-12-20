# World-update type-B gate. Included by tick.mk.

UPDATE_WORLD_TEST := $(OUT)/update_world_test
UPDATE_WORLD_TEST_ASAN := $(OUT)/update_world_test.asan
WORLD_UPDATE_CONFS := $(wildcard $(TICK_CONF_ROOT)/world-update/*.conf)

$(UPDATE_WORLD_TEST): tests/update_world_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/world/update_world.h include/terraria/tick_sim.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/update_world_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(UPDATE_WORLD_TEST_ASAN): tests/update_world_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/world/update_world.h include/terraria/tick_sim.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) $(TICK_INC) -o $@ tests/update_world_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(UPDATE_WORLD_TEST)

.PHONY: tick-accept-world-update

tick-accept-world-update: $(TICK_ACCEPT) $(UPDATE_WORLD_TEST)
	$(UPDATE_WORLD_TEST)
	@if [ -z "$(WORLD_UPDATE_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-update/*.conf"; exit 2; \
	fi
	@for c in $(WORLD_UPDATE_CONFS); do \
		abs=$$(cd $$(dirname $$c) && pwd)/$$(basename $$c); \
		echo "tick-accept-world-update $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-update"
