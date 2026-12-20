# Player.Update fall-damage block. Included from tick.mk.
# Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/fall.c

PLAYER_FALL_DAMAGE_CONF_DIR := $(TICK_CONF_ROOT)/player-fall-damage
PLAYER_FALL_DAMAGE_CONFS := $(sort $(wildcard $(PLAYER_FALL_DAMAGE_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-fall-damage

tick-accept-player-fall-damage: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_FALL_DAMAGE_CONFS)" ]; then echo "FAIL no player-fall-damage confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_FALL_DAMAGE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-fall-damage"
