# Dungeon-spirit aiStyle 56 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE56_TEST := $(OUT)/npc_style56_test
NPC_STYLE56_TEST_ASAN := $(OUT)/npc_style56_test.asan
NPC_STYLE56_CONF_DIR := $(TICK_CONF_ROOT)/npc-style56
NPC_STYLE56_CONFS := $(sort $(wildcard $(NPC_STYLE56_CONF_DIR)/*.conf))

$(NPC_STYLE56_TEST): tests/npc_style56_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style56_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE56_TEST_ASAN): tests/npc_style56_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style56_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE56_TEST)

.PHONY: tick-accept-npc-style56

tick-accept-npc-style56: $(TICK_ACCEPT) $(NPC_STYLE56_TEST)
	$(NPC_STYLE56_TEST)
	@if [ -z "$(NPC_STYLE56_CONFS)" ]; then echo "FAIL no npc-style56 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE56_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style56"
