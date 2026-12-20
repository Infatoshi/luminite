# Remaining Player.ItemCheck melee hit residues. melee_hit.c is already
# linked from player-melee-hit-effects.mk.

PLAYER_MELEE_HIT_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-melee-hit-residues
PLAYER_MELEE_HIT_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_MELEE_HIT_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-melee-hit-residues

tick-accept-player-melee-hit-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_MELEE_HIT_RESIDUES_CONFS)" ]; then echo "FAIL no player-melee-hit-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_MELEE_HIT_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-melee-hit-residues"
