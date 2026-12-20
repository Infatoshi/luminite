# NPC.CheckActive / UpdateNPC despawn type-B gate. Included from tick.mk.

NPC_DESPAWN_TEST := $(OUT)/npc_despawn_test
NPC_DESPAWN_TEST_ASAN := $(OUT)/npc_despawn_test.asan
NPC_DESPAWN_CONF_DIR := $(TICK_CONF_ROOT)/npc-despawn
NPC_DESPAWN_CONFS := $(sort $(wildcard $(NPC_DESPAWN_CONF_DIR)/*.conf))

$(NPC_DESPAWN_TEST): tests/npc_despawn_test.c \
		include/terraria/npc/npc.h include/terraria/tick_driver.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_despawn_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_DESPAWN_TEST_ASAN): tests/npc_despawn_test.c \
		include/terraria/npc/npc.h include/terraria/tick_driver.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_despawn_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_DESPAWN_TEST)

.PHONY: tick-accept-npc-despawn

tick-accept-npc-despawn: $(TICK_ACCEPT) $(NPC_DESPAWN_TEST)
	$(NPC_DESPAWN_TEST)
	@if [ -z "$(NPC_DESPAWN_CONFS)" ]; then echo "FAIL no npc-despawn confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_DESPAWN_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-despawn"
