# Player.ItemCheck residue arms. Included from tick.mk.
# Overlap: item_check.c is already linked by player-item-swing.mk;
# item_consume.c / mount.c are existing helper owners.

PLAYER_ITEM_CHECK_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-item-check-residues
PLAYER_ITEM_CHECK_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_ITEM_CHECK_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-check-residues

tick-accept-player-item-check-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_CHECK_RESIDUES_CONFS)" ]; then echo "FAIL no player-item-check-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_CHECK_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-check-residues"
