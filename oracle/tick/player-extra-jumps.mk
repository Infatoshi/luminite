# ExtraJump arms of Player.JumpMovement. Included from tick.mk.
# Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/extra_jumps.c

PLAYER_EXTRA_JUMPS_CONF_DIR := $(TICK_CONF_ROOT)/player-extra-jumps
PLAYER_EXTRA_JUMPS_CONFS := $(sort $(wildcard $(PLAYER_EXTRA_JUMPS_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-extra-jumps

tick-accept-player-extra-jumps: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_EXTRA_JUMPS_CONFS)" ]; then \
		echo "FAIL no player-extra-jumps confs"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(PLAYER_EXTRA_JUMPS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-extra-jumps"
