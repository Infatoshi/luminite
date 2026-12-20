# Collision.SwitchTiles for projectiles. Included from tick.mk.

PROJ_SWITCH_TILES_CONF_DIR := $(TICK_CONF_ROOT)/projectile-switch-tiles
PROJ_SWITCH_TILES_CONFS := $(sort $(wildcard $(PROJ_SWITCH_TILES_CONF_DIR)/*.conf))

.PHONY: tick-accept-projectile-switch-tiles

tick-accept-projectile-switch-tiles: $(TICK_ACCEPT)
	@if [ -z "$(PROJ_SWITCH_TILES_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/projectile-switch-tiles/*.conf"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(PROJ_SWITCH_TILES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-projectile-switch-tiles"
