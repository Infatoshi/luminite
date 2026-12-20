# Old One's Army walker aiStyle 107 Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_STYLE107_TEST := $(OUT)/npc_style107_test
NPC_STYLE107_TEST_ASAN := $(OUT)/npc_style107_test.asan
NPC_STYLE107_CONF_DIR := $(TICK_CONF_ROOT)/npc-style107
NPC_STYLE107_CONFS := $(sort $(wildcard $(NPC_STYLE107_CONF_DIR)/*.conf))

$(NPC_STYLE107_TEST): tests/npc_style107_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_style107_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_STYLE107_TEST_ASAN): tests/npc_style107_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_style107_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_STYLE107_TEST)

.PHONY: tick-accept-npc-style107

tick-accept-npc-style107: $(TICK_ACCEPT) $(NPC_STYLE107_TEST)
	$(NPC_STYLE107_TEST)
	@if [ -z "$(NPC_STYLE107_CONFS)" ]; then echo "FAIL no npc-style107 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE107_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style107"
