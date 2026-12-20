# Player.ItemCheck_CheckCanUse / AddBuff / drink / pet / ammo-cost residues.
# Included from tick.mk. item_consume.c is already linked by player-item-consume.mk.

PLAYER_ITEM_CONSUME_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-item-consume-residues
PLAYER_ITEM_CONSUME_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_ITEM_CONSUME_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-consume-residues

tick-accept-player-item-consume-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_CONSUME_RESIDUES_CONFS)" ]; then echo "FAIL no player-item-consume-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_CONSUME_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-consume-residues"
