# Prime Saw aiStyle 33 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE33_TEST := $(OUT)/npc_style33_test
NPC_STYLE33_TEST_ASAN := $(OUT)/npc_style33_test.asan
NPC_STYLE33_CONF_DIR := $(TICK_CONF_ROOT)/npc-style33
NPC_STYLE33_CONFS := $(sort $(wildcard $(NPC_STYLE33_CONF_DIR)/*.conf))

$(NPC_STYLE33_TEST): tests/npc_style33_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style33_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE33_TEST_ASAN): tests/npc_style33_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style33_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE33_TEST)

.PHONY: tick-accept-npc-style33

tick-accept-npc-style33: $(TICK_ACCEPT) $(NPC_STYLE33_TEST)
	$(NPC_STYLE33_TEST)
	@if [ -z "$(NPC_STYLE33_CONFS)" ]; then echo "FAIL no npc-style33 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE33_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style33"
