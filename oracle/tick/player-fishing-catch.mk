# Player fishing catch type-B phases. Included from tick.mk.
# Overlap: projectile aiStyle 61 bobber physics; player-item-swing item_check.c.

TICK_DRIVER_LINK += sim/player/fishing.c sim/player/item_check.c

PLAYER_FISHING_CATCH_CONF_DIR := $(TICK_CONF_ROOT)/player-fishing-catch
PLAYER_FISHING_CATCH_CONFS := $(sort $(wildcard $(PLAYER_FISHING_CATCH_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-fishing-catch

tick-accept-player-fishing-catch: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_FISHING_CATCH_CONFS)" ]; then echo "FAIL no player-fishing-catch confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_FISHING_CATCH_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-fishing-catch"
