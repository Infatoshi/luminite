# Player.GrappleMovement + projectile AI style 7 pairing. Included from tick.mk.
# Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/grapple.c

PLAYER_GRAPPLE_TEST := $(OUT)/player_grapple_test
PLAYER_GRAPPLE_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/player-grapple)
PLAYER_GRAPPLE_CONFS := $(sort $(wildcard $(PLAYER_GRAPPLE_CONF_DIR)/*.conf))

$(PLAYER_GRAPPLE_TEST): tests/player_grapple_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_grapple_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_GRAPPLE_TEST)

.PHONY: tick-accept-player-grapple

tick-accept-player-grapple: $(TICK_ACCEPT) $(PLAYER_GRAPPLE_TEST)
	$(PLAYER_GRAPPLE_TEST)
	@if [ -z "$(PLAYER_GRAPPLE_CONFS)" ]; then echo "FAIL no player-grapple confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_GRAPPLE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-grapple"
