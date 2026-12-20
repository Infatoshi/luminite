# NPC.SpawnNPC type-B gate. Included from tick.mk.

NPC_SPAWN_TEST := $(OUT)/npc_spawn_test
NPC_SPAWN_TEST_ASAN := $(OUT)/npc_spawn_test.asan
NPC_SPAWN_CONF_DIR := $(TICK_CONF_ROOT)/npc-spawn
NPC_SPAWN_CONFS := $(sort $(wildcard $(NPC_SPAWN_CONF_DIR)/*.conf))

$(NPC_SPAWN_TEST): tests/npc_spawn_test.c \
		include/terraria/npc/npc.h include/terraria/tick_driver.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_spawn_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_SPAWN_TEST_ASAN): tests/npc_spawn_test.c \
		include/terraria/npc/npc.h include/terraria/tick_driver.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_spawn_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_SPAWN_TEST)

.PHONY: tick-accept-npc-spawn

tick-accept-npc-spawn: $(TICK_ACCEPT) $(NPC_SPAWN_TEST)
	$(NPC_SPAWN_TEST)
	@if [ -z "$(NPC_SPAWN_CONFS)" ]; then echo "FAIL no npc-spawn confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_SPAWN_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-spawn"
