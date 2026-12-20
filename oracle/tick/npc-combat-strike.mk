# NPC combat lifecycle hit-side type B gate. Included from tick.mk.

NPC_COMBAT_STRIKE_TEST := $(OUT)/npc_combat_strike_test
NPC_COMBAT_STRIKE_TEST_ASAN := $(OUT)/npc_combat_strike_test.asan
NPC_COMBAT_STRIKE_CONF_DIR := $(TICK_CONF_ROOT)/npc-combat-strike
NPC_COMBAT_STRIKE_CONFS := $(sort $(wildcard $(NPC_COMBAT_STRIKE_CONF_DIR)/*.conf))

$(NPC_COMBAT_STRIKE_TEST): tests/npc_combat_strike_test.c \
		include/terraria/npc/combat.h include/terraria/tick_driver.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_combat_strike_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_COMBAT_STRIKE_TEST_ASAN): tests/npc_combat_strike_test.c \
		include/terraria/npc/combat.h include/terraria/tick_driver.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_combat_strike_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_COMBAT_STRIKE_TEST)

.PHONY: tick-accept-npc-combat-strike

tick-accept-npc-combat-strike: $(TICK_ACCEPT) $(NPC_COMBAT_STRIKE_TEST)
	$(NPC_COMBAT_STRIKE_TEST)
	@if [ -z "$(NPC_COMBAT_STRIKE_CONFS)" ]; then echo "FAIL no npc-combat-strike confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_COMBAT_STRIKE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-combat-strike"
