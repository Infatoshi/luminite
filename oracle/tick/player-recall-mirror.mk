# Player.ItemCheck Magic Mirror / Ice Mirror / Cell Phone recall.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/recall.c

PLAYER_RECALL_MIRROR_CONF_DIR := $(TICK_CONF_ROOT)/player-recall-mirror
PLAYER_RECALL_MIRROR_CONFS := $(sort $(wildcard $(PLAYER_RECALL_MIRROR_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-recall-mirror

tick-accept-player-recall-mirror: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_RECALL_MIRROR_CONFS)" ]; then echo "FAIL no player-recall-mirror confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_RECALL_MIRROR_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-recall-mirror"
