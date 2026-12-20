# Player fishing residue arms type-B gate. Included from tick.mk.
# fishing.c is already in TICK_DRIVER_LINK via player-fishing-catch.mk.

PLAYER_FISHING_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-fishing-residues
PLAYER_FISHING_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_FISHING_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-fishing-residues

tick-accept-player-fishing-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_FISHING_RESIDUES_CONFS)" ]; then echo "FAIL no player-fishing-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_FISHING_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-fishing-residues"
