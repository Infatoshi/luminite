# Player.QuickHeal / QuickMana / QuickBuff and the Update control block.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/quick_actions.c sim/tables/buff.c

PLAYER_QUICK_ACTIONS_CONF_DIR := $(TICK_CONF_ROOT)/player-quick-actions
PLAYER_QUICK_ACTIONS_CONFS := $(sort $(wildcard $(PLAYER_QUICK_ACTIONS_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-quick-actions

tick-accept-player-quick-actions: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_QUICK_ACTIONS_CONFS)" ]; then echo "FAIL no player-quick-actions confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_QUICK_ACTIONS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-quick-actions"
