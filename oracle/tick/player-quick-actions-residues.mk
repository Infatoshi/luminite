# Player.QuickHeal / QuickMana / QuickBuff / QuickMount residue arms.
# Included from tick.mk. Does not edit hellstone/Makefile.
# quick_actions.c is already linked from player-quick-actions.mk.

PLAYER_QUICK_ACTIONS_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-quick-actions-residues
PLAYER_QUICK_ACTIONS_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_QUICK_ACTIONS_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-quick-actions-residues

tick-accept-player-quick-actions-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_QUICK_ACTIONS_RESIDUES_CONFS)" ]; then echo "FAIL no player-quick-actions-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_QUICK_ACTIONS_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-quick-actions-residues"
