# Player lava / honey type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile. Additive to TICK_DRIVER_LINK.

TICK_DRIVER_LINK += sim/player/lava_honey.c

PLAYER_LAVA_HONEY_TEST := $(OUT)/player_lava_honey_test
PLAYER_LAVA_HONEY_CONF_DIR := $(TICK_CONF_ROOT)/player-lava-honey
PLAYER_LAVA_HONEY_CONFS := $(sort $(wildcard $(PLAYER_LAVA_HONEY_CONF_DIR)/*.conf))

$(PLAYER_LAVA_HONEY_TEST): tests/player_lava_honey_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_lava_honey_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_LAVA_HONEY_TEST)

.PHONY: tick-accept-player-lava-honey

tick-accept-player-lava-honey: $(TICK_ACCEPT) $(PLAYER_LAVA_HONEY_TEST)
	$(PLAYER_LAVA_HONEY_TEST)
	@if [ -z "$(PLAYER_LAVA_HONEY_CONFS)" ]; then echo "FAIL no player-lava-honey confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_LAVA_HONEY_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-lava-honey"
