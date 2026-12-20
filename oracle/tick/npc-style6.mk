# Giant Worm aiStyle 6 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE6_TEST := $(OUT)/npc_style6_test
NPC_STYLE6_TEST_ASAN := $(OUT)/npc_style6_test.asan
NPC_STYLE6_CONF_DIR := $(TICK_CONF_ROOT)/npc-style6
NPC_STYLE6_CONFS := $(sort $(wildcard $(NPC_STYLE6_CONF_DIR)/*.conf))

$(NPC_STYLE6_TEST): tests/npc_style6_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style6_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE6_TEST_ASAN): tests/npc_style6_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style6_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE6_TEST)

.PHONY: tick-accept-npc-style6

tick-accept-npc-style6: $(TICK_ACCEPT) $(NPC_STYLE6_TEST)
	$(NPC_STYLE6_TEST)
	@if [ -z "$(NPC_STYLE6_CONFS)" ]; then echo "FAIL no npc-style6 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE6_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style6"
