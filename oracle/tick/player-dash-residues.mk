# Remaining Player.DashMovement / DoCommonDashHandle / double-tap residues.
# dash.c is already linked from player-dash.mk.

PLAYER_DASH_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-dash-residues
PLAYER_DASH_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_DASH_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-dash-residues

tick-accept-player-dash-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_DASH_RESIDUES_CONFS)" ]; then echo "FAIL no player-dash-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_DASH_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-dash-residues"
