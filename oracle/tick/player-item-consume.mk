# Player.ItemCheck consumable arm. Included from tick.mk.

TICK_DRIVER_LINK += sim/player/item_consume.c sim/tables/buff.c

PLAYER_ITEM_CONSUME_CONF_DIR := $(TICK_CONF_ROOT)/player-item-consume
PLAYER_ITEM_CONSUME_CONFS := $(sort $(wildcard $(PLAYER_ITEM_CONSUME_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-consume

tick-accept-player-item-consume: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_CONSUME_CONFS)" ]; then echo "FAIL no player-item-consume confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_CONSUME_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-consume"
