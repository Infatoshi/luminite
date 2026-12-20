# Remaining NPC.FindFrame arms Type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_FIND_FRAME_STYLES_TEST := $(OUT)/npc_find_frame_styles_test
NPC_FIND_FRAME_STYLES_TEST_ASAN := $(OUT)/npc_find_frame_styles_test.asan
NPC_FIND_FRAME_STYLES_CONF_DIR := $(TICK_CONF_ROOT)/npc-find-frame-styles
NPC_FIND_FRAME_STYLES_CONFS := $(sort $(wildcard $(NPC_FIND_FRAME_STYLES_CONF_DIR)/*.conf))

$(NPC_FIND_FRAME_STYLES_TEST): tests/npc_find_frame_styles_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_find_frame_styles_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_FIND_FRAME_STYLES_TEST_ASAN): tests/npc_find_frame_styles_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_SAN_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_find_frame_styles_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_FIND_FRAME_STYLES_TEST)

.PHONY: tick-accept-npc-find-frame-styles

tick-accept-npc-find-frame-styles: $(TICK_ACCEPT) $(NPC_FIND_FRAME_STYLES_TEST)
	$(NPC_FIND_FRAME_STYLES_TEST)
	@if [ -z "$(NPC_FIND_FRAME_STYLES_CONFS)" ]; then echo "FAIL no npc-find-frame-styles confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_FIND_FRAME_STYLES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-find-frame-styles"
