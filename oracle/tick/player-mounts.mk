# Player mount block (UpdateEffects / UpdateFrame / SetMount / Dismount).
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/mount.c sim/player/minecart.c

PLAYER_MOUNTS_TEST := $(OUT)/player_mounts_test
PLAYER_MOUNTS_CONF_DIR := $(TICK_CONF_ROOT)/player-mounts
PLAYER_MOUNTS_CONFS := $(sort $(wildcard $(PLAYER_MOUNTS_CONF_DIR)/*.conf))

$(PLAYER_MOUNTS_TEST): tests/player_mounts_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_mounts_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_MOUNTS_TEST)

.PHONY: tick-accept-player-mounts

tick-accept-player-mounts: $(TICK_ACCEPT) $(PLAYER_MOUNTS_TEST)
	$(PLAYER_MOUNTS_TEST)
	@if [ -z "$(PLAYER_MOUNTS_CONFS)" ]; then echo "FAIL no player-mounts confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_MOUNTS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-mounts"
