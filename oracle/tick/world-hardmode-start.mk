# Hardmode StartHardmode / smCallBack type-B gate. Included by tick.mk.

HARDMODE_START_TEST := $(OUT)/hardmode_start_test
HARDMODE_START_TEST_ASAN := $(OUT)/hardmode_start_test.asan
WORLD_HARDMODE_START_CONFS := $(wildcard $(TICK_CONF_ROOT)/world-hardmode-start/*.conf)

$(HARDMODE_START_TEST): tests/hardmode_start_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/world/hardmode_start.h include/terraria/tick_sim.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/hardmode_start_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(HARDMODE_START_TEST_ASAN): tests/hardmode_start_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/world/hardmode_start.h include/terraria/tick_sim.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) $(TICK_INC) -o $@ tests/hardmode_start_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(HARDMODE_START_TEST)

.PHONY: tick-accept-world-hardmode-start

tick-accept-world-hardmode-start: $(TICK_ACCEPT) $(HARDMODE_START_TEST)
	$(HARDMODE_START_TEST)
	@if [ -z "$(WORLD_HARDMODE_START_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/world-hardmode-start/*.conf"; exit 2; \
	fi
	@for c in $(WORLD_HARDMODE_START_CONFS); do \
		abs=$$(cd $$(dirname $$c) && pwd)/$$(basename $$c); \
		echo "tick-accept-world-hardmode-start $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-world-hardmode-start"
