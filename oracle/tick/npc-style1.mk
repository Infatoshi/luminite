# Blue Slime aiStyle 1 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE1_TEST := $(OUT)/npc_style1_test
NPC_STYLE1_TEST_ASAN := $(OUT)/npc_style1_test.asan
NPC_STYLE1_SRCS := sim/npc/npc_update.c sim/npc/ai_style_001.c sim/npc/npc_collision.c
NPC_STYLE1_CONF_DIR := $(TICK_CONF_ROOT)/npc-style1
NPC_STYLE1_CONFS := $(sort $(wildcard $(NPC_STYLE1_CONF_DIR)/*.conf))

$(NPC_STYLE1_TEST): tests/npc_style1_test.c $(NPC_STYLE1_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style1_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE1_TEST_ASAN): tests/npc_style1_test.c $(NPC_STYLE1_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style1_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE1_TEST)

.PHONY: tick-accept-npc-style1

tick-accept-npc-style1: $(TICK_ACCEPT) $(NPC_STYLE1_TEST)
	$(NPC_STYLE1_TEST)
	@if [ -z "$(NPC_STYLE1_CONFS)" ]; then echo "FAIL no npc-style1 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE1_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style1"
