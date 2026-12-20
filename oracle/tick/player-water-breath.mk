# Player water / breath type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile. Additive to TICK_DRIVER_LINK.

TICK_DRIVER_LINK += sim/player/water.c

PLAYER_WATER_BREATH_TEST := $(OUT)/player_water_breath_test
PLAYER_WATER_BREATH_CONF_DIR := $(TICK_CONF_ROOT)/player-water-breath
PLAYER_WATER_BREATH_CONFS := $(sort $(wildcard $(PLAYER_WATER_BREATH_CONF_DIR)/*.conf))

$(PLAYER_WATER_BREATH_TEST): tests/player_water_breath_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_water_breath_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_WATER_BREATH_TEST)

.PHONY: tick-accept-player-water-breath

tick-accept-player-water-breath: $(TICK_ACCEPT) $(PLAYER_WATER_BREATH_TEST)
	$(PLAYER_WATER_BREATH_TEST)
	@if [ -z "$(PLAYER_WATER_BREATH_CONFS)" ]; then echo "FAIL no player-water-breath confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_WATER_BREATH_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-water-breath"
