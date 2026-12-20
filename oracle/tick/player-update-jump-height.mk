# Player.UpdateJumpHeight and Player.JumpMovement type-B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/jump.c

PLAYER_UPDATE_JUMP_HEIGHT_CONF_DIR := $(TICK_CONF_ROOT)/player-update-jump-height
PLAYER_UPDATE_JUMP_HEIGHT_CONFS := $(sort $(wildcard $(PLAYER_UPDATE_JUMP_HEIGHT_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-update-jump-height

tick-accept-player-update-jump-height: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_UPDATE_JUMP_HEIGHT_CONFS)" ]; then \
		echo "FAIL no player-update-jump-height confs"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(PLAYER_UPDATE_JUMP_HEIGHT_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-update-jump-height"
