# Windy Balloon aiStyle 113 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE113_TEST := $(OUT)/npc_style113_test
NPC_STYLE113_TEST_ASAN := $(OUT)/npc_style113_test.asan
NPC_STYLE113_CONF_DIR := $(TICK_CONF_ROOT)/npc-style113
NPC_STYLE113_CONFS := $(sort $(wildcard $(NPC_STYLE113_CONF_DIR)/*.conf))

$(NPC_STYLE113_TEST): tests/npc_style113_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style113_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE113_TEST_ASAN): tests/npc_style113_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style113_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE113_TEST)

.PHONY: tick-accept-npc-style113

tick-accept-npc-style113: $(TICK_ACCEPT) $(NPC_STYLE113_TEST)
	$(NPC_STYLE113_TEST)
	@if [ -z "$(NPC_STYLE113_CONFS)" ]; then echo "FAIL no npc-style113 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE113_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style113"
