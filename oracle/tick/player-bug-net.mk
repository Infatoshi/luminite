# Player.ItemCheck CatchingTool / NPC.CatchNPC. Included from tick.mk.

TICK_DRIVER_LINK += sim/player/bug_net.c

PLAYER_BUG_NET_CONF_DIR := $(TICK_CONF_ROOT)/player-bug-net
PLAYER_BUG_NET_CONFS := $(sort $(wildcard $(PLAYER_BUG_NET_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-bug-net

tick-accept-player-bug-net: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_BUG_NET_CONFS)" ]; then echo "FAIL no player-bug-net confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_BUG_NET_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-bug-net"
