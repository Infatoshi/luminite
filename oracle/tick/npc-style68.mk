# Duck aiStyle 68 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE68_TEST := $(OUT)/npc_style68_test
NPC_STYLE68_TEST_ASAN := $(OUT)/npc_style68_test.asan
NPC_STYLE68_CONF_DIR := $(TICK_CONF_ROOT)/npc-style68
NPC_STYLE68_CONFS := $(sort $(wildcard $(NPC_STYLE68_CONF_DIR)/*.conf))

$(NPC_STYLE68_TEST): tests/npc_style68_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style68_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE68_TEST_ASAN): tests/npc_style68_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style68_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE68_TEST)

.PHONY: tick-accept-npc-style68

tick-accept-npc-style68: $(TICK_ACCEPT) $(NPC_STYLE68_TEST)
	$(NPC_STYLE68_TEST)
	@if [ -z "$(NPC_STYLE68_CONFS)" ]; then echo "FAIL no npc-style68 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE68_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style68"
