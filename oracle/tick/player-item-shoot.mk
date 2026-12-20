# Player.ItemCheck shoot arm (bow, gun, staff). Included from tick.mk.

TICK_DRIVER_LINK += sim/player/item_check.c sim/player/item_shoot.c

PLAYER_ITEM_SHOOT_CONF_DIR := $(TICK_CONF_ROOT)/player-item-shoot
PLAYER_ITEM_SHOOT_CONFS := $(sort $(wildcard $(PLAYER_ITEM_SHOOT_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-item-shoot

tick-accept-player-item-shoot: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ITEM_SHOOT_CONFS)" ]; then echo "FAIL no player-item-shoot confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ITEM_SHOOT_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-item-shoot"
