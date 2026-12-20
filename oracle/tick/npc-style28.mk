# Wall of Flesh eye aiStyle 28 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE28_TEST := $(OUT)/npc_style28_test
NPC_STYLE28_TEST_ASAN := $(OUT)/npc_style28_test.asan
NPC_STYLE28_CONF_DIR := $(TICK_CONF_ROOT)/npc-style28
NPC_STYLE28_CONFS := $(sort $(wildcard $(NPC_STYLE28_CONF_DIR)/*.conf))

$(NPC_STYLE28_TEST): tests/npc_style28_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style28_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE28_TEST_ASAN): tests/npc_style28_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style28_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE28_TEST)

.PHONY: tick-accept-npc-style28

tick-accept-npc-style28: $(TICK_ACCEPT) $(NPC_STYLE28_TEST)
	$(NPC_STYLE28_TEST)
	@if [ -z "$(NPC_STYLE28_CONFS)" ]; then echo "FAIL no npc-style28 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE28_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style28"
