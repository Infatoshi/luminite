# Charging-runner aiStyle 26 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE26_TEST := $(OUT)/npc_style26_test
NPC_STYLE26_TEST_ASAN := $(OUT)/npc_style26_test.asan
NPC_STYLE26_CONF_DIR := $(TICK_CONF_ROOT)/npc-style26
NPC_STYLE26_CONFS := $(sort $(wildcard $(NPC_STYLE26_CONF_DIR)/*.conf))

$(NPC_STYLE26_TEST): tests/npc_style26_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style26_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE26_TEST_ASAN): tests/npc_style26_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style26_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE26_TEST)

.PHONY: tick-accept-npc-style26

tick-accept-npc-style26: $(TICK_ACCEPT) $(NPC_STYLE26_TEST)
	$(NPC_STYLE26_TEST)
	@if [ -z "$(NPC_STYLE26_CONFS)" ]; then echo "FAIL no npc-style26 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE26_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style26"
