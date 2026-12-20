# Ancient Light aiStyle 100 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE100_TEST := $(OUT)/npc_style100_test
NPC_STYLE100_TEST_ASAN := $(OUT)/npc_style100_test.asan
NPC_STYLE100_CONF_DIR := $(TICK_CONF_ROOT)/npc-style100
NPC_STYLE100_CONFS := $(sort $(wildcard $(NPC_STYLE100_CONF_DIR)/*.conf))

$(NPC_STYLE100_TEST): tests/npc_style100_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style100_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE100_TEST_ASAN): tests/npc_style100_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style100_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE100_TEST)

.PHONY: tick-accept-npc-style100

tick-accept-npc-style100: $(TICK_ACCEPT) $(NPC_STYLE100_TEST)
	$(NPC_STYLE100_TEST)
	@if [ -z "$(NPC_STYLE100_CONFS)" ]; then echo "FAIL no npc-style100 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE100_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style100"
