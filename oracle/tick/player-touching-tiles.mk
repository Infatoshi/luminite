# Player.UpdateTouchingTiles / ApplyTouchDamage / StickyMovement.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/touch.c

PLAYER_TOUCHING_TILES_TEST := $(OUT)/player_touching_tiles_test
PLAYER_TOUCHING_TILES_CONF_DIR := $(TICK_CONF_ROOT)/player-touching-tiles
PLAYER_TOUCHING_TILES_CONFS := $(sort $(wildcard $(PLAYER_TOUCHING_TILES_CONF_DIR)/*.conf))

$(PLAYER_TOUCHING_TILES_TEST): tests/player_touching_tiles_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_touching_tiles_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_TOUCHING_TILES_TEST)

.PHONY: tick-accept-player-touching-tiles

tick-accept-player-touching-tiles: $(TICK_ACCEPT) $(PLAYER_TOUCHING_TILES_TEST)
	$(PLAYER_TOUCHING_TILES_TEST)
	@if [ -z "$(PLAYER_TOUCHING_TILES_CONFS)" ]; then echo "FAIL no player-touching-tiles confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_TOUCHING_TILES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-touching-tiles"
