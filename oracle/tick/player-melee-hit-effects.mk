# Remaining Player.ItemCheck melee hit arms. Included from tick.mk.

TICK_DRIVER_LINK += sim/player/melee_hit.c

PLAYER_MELEE_HIT_EFFECTS_CONF_DIR := $(TICK_CONF_ROOT)/player-melee-hit-effects
PLAYER_MELEE_HIT_EFFECTS_CONFS := $(sort $(wildcard $(PLAYER_MELEE_HIT_EFFECTS_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-melee-hit-effects

tick-accept-player-melee-hit-effects: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_MELEE_HIT_EFFECTS_CONFS)" ]; then echo "FAIL no player-melee-hit-effects confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_MELEE_HIT_EFFECTS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-melee-hit-effects"
