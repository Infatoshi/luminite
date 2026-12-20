# Spore aiStyle 50 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE50_TEST := $(OUT)/npc_style50_test
NPC_STYLE50_TEST_ASAN := $(OUT)/npc_style50_test.asan
NPC_STYLE50_CONF_DIR := $(TICK_CONF_ROOT)/npc-style50
NPC_STYLE50_CONFS := $(sort $(wildcard $(NPC_STYLE50_CONF_DIR)/*.conf))

$(NPC_STYLE50_TEST): tests/npc_style50_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style50_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE50_TEST_ASAN): tests/npc_style50_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style50_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE50_TEST)

.PHONY: tick-accept-npc-style50

tick-accept-npc-style50: $(TICK_ACCEPT) $(NPC_STYLE50_TEST)
	$(NPC_STYLE50_TEST)
	@if [ -z "$(NPC_STYLE50_CONFS)" ]; then echo "FAIL no npc-style50 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE50_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style50"
