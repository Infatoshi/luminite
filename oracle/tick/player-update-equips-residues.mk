# Player.UpdateEquips / UpdateArmorSets remaining fail-closed arms.
# Included from tick.mk. equips.c is already in TICK_DRIVER_LINK.

PLAYER_UPDATE_EQUIPS_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-update-equips-residues
PLAYER_UPDATE_EQUIPS_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_UPDATE_EQUIPS_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-update-equips-residues

tick-accept-player-update-equips-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_UPDATE_EQUIPS_RESIDUES_CONFS)" ]; then \
		echo "FAIL no player-update-equips-residues confs"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(PLAYER_UPDATE_EQUIPS_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-update-equips-residues"
