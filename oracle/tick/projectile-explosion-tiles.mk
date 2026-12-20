# Explosive projectile Kill / ExplodeTiles type B gate. Included from tick.mk.

PROJ_EXPLOSION_TEST := $(OUT)/projectile_explosion_tiles_test
PROJ_EXPLOSION_TEST_ASAN := $(OUT)/projectile_explosion_tiles_test.asan
PROJ_EXPLOSION_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/projectile-explosion-tiles)
PROJ_EXPLOSION_CONFS := $(sort $(wildcard $(PROJ_EXPLOSION_CONF_DIR)/*.conf))

$(PROJ_EXPLOSION_TEST): tests/projectile_explosion_tiles_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/explosion.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/projectile_explosion_tiles_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_EXPLOSION_TEST_ASAN): tests/projectile_explosion_tiles_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/explosion.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/projectile_explosion_tiles_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_EXPLOSION_TEST)

.PHONY: tick-accept-projectile-explosion-tiles

tick-accept-projectile-explosion-tiles: $(TICK_ACCEPT) $(PROJ_EXPLOSION_TEST)
	$(PROJ_EXPLOSION_TEST)
	@if [ -z "$(PROJ_EXPLOSION_CONFS)" ]; then echo "FAIL no projectile-explosion-tiles confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_EXPLOSION_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-projectile-explosion-tiles"
