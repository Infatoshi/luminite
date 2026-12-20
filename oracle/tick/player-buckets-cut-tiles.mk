# Player.ItemCheck remaining tool arms: UseBuckets, CutTiles, CatchCritters,
# ReleaseCritter, channel toolTime, ApplyReuseDelay, CanAutoReuseItem glove.
# item_check.c is already linked by player-item-swing.mk.

PLAYER_BUCKETS_CUT_TILES_CONF_DIR := $(TICK_CONF_ROOT)/player-buckets-cut-tiles
PLAYER_BUCKETS_CUT_TILES_CONFS := $(sort $(wildcard $(PLAYER_BUCKETS_CUT_TILES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-buckets-cut-tiles

tick-accept-player-buckets-cut-tiles: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_BUCKETS_CUT_TILES_CONFS)" ]; then echo "FAIL no player-buckets-cut-tiles confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_BUCKETS_CUT_TILES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-buckets-cut-tiles"
