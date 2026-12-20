# NPC slot lifecycle type-B gate. Included from tick.mk.

NPC_SLOT_REUSE_TEST := $(OUT)/npc_slot_reuse_test
NPC_SLOT_REUSE_TEST_ASAN := $(OUT)/npc_slot_reuse_test.asan
NPC_SLOT_REUSE_CONF_DIR := $(TICK_CONF_ROOT)/npc-slot-reuse
NPC_SLOT_REUSE_CONFS := $(sort $(wildcard $(NPC_SLOT_REUSE_CONF_DIR)/*.conf))

$(NPC_SLOT_REUSE_TEST): tests/npc_slot_reuse_test.c \
		include/terraria/npc/npc.h include/terraria/tick_driver.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_slot_reuse_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_SLOT_REUSE_TEST_ASAN): tests/npc_slot_reuse_test.c \
		include/terraria/npc/npc.h include/terraria/tick_driver.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_slot_reuse_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_SLOT_REUSE_TEST)

.PHONY: tick-accept-npc-slot-reuse

tick-accept-npc-slot-reuse: $(TICK_ACCEPT) $(NPC_SLOT_REUSE_TEST)
	$(NPC_SLOT_REUSE_TEST)
	@if [ -z "$(NPC_SLOT_REUSE_CONFS)" ]; then echo "FAIL no npc-slot-reuse confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_SLOT_REUSE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-slot-reuse"
