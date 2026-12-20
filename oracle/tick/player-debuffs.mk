# Player.UpdateBuffs debuff arms / DelBuff / AddBuff.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/debuffs.c

PLAYER_DEBUFFS_CONF_DIR := $(TICK_CONF_ROOT)/player-debuffs
PLAYER_DEBUFFS_CONFS := $(sort $(wildcard $(PLAYER_DEBUFFS_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-debuffs

tick-accept-player-debuffs: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_DEBUFFS_CONFS)" ]; then echo "FAIL no player-debuffs confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_DEBUFFS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-debuffs"
