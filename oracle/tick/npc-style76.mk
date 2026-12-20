# Martian Saucer aiStyle 76 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE76_TEST := $(OUT)/npc_style76_test
NPC_STYLE76_TEST_ASAN := $(OUT)/npc_style76_test.asan
NPC_STYLE76_CONF_DIR := $(TICK_CONF_ROOT)/npc-style76
NPC_STYLE76_CONFS := $(sort $(wildcard $(NPC_STYLE76_CONF_DIR)/*.conf))

$(NPC_STYLE76_TEST): tests/npc_style76_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style76_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE76_TEST_ASAN): tests/npc_style76_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style76_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE76_TEST)

.PHONY: tick-accept-npc-style76

tick-accept-npc-style76: $(TICK_ACCEPT) $(NPC_STYLE76_TEST)
	$(NPC_STYLE76_TEST)
	@if [ -z "$(NPC_STYLE76_CONFS)" ]; then echo "FAIL no npc-style76 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE76_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style76"
