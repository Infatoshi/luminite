# Projectile tile collision shell type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_TILE_COLLIDE_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/projectile-tile-collide)
PROJ_TILE_COLLIDE_CONFS := $(sort $(wildcard $(PROJ_TILE_COLLIDE_CONF_DIR)/*.conf))

.PHONY: tick-accept-projectile-tile-collide

tick-accept-projectile-tile-collide: $(TICK_ACCEPT)
	@if [ -z "$(PROJ_TILE_COLLIDE_CONFS)" ]; then echo "FAIL no projectile-tile-collide confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_TILE_COLLIDE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-projectile-tile-collide"
