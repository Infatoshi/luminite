# NPC death events (DoDeathEvents, downed flags) type B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

NPC_DEATH_EVENTS_TEST := $(OUT)/npc_death_events_test
NPC_DEATH_EVENTS_TEST_ASAN := $(OUT)/npc_death_events_test.asan
NPC_DEATH_EVENTS_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/npc-death-events)
NPC_DEATH_EVENTS_CONFS := $(sort $(wildcard $(NPC_DEATH_EVENTS_CONF_DIR)/*.conf))

$(NPC_DEATH_EVENTS_TEST): tests/npc_death_events_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/npc/npc.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_death_events_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_DEATH_EVENTS_TEST_ASAN): tests/npc_death_events_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/npc/npc.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_death_events_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_DEATH_EVENTS_TEST)

.PHONY: tick-accept-npc-death-events

tick-accept-npc-death-events: $(TICK_ACCEPT) $(NPC_DEATH_EVENTS_TEST)
	$(NPC_DEATH_EVENTS_TEST)
	@if [ -z "$(NPC_DEATH_EVENTS_CONFS)" ]; then echo "FAIL no npc-death-events confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_DEATH_EVENTS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-death-events"
