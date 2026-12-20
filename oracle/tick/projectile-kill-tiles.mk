# Projectile.CutTiles / Kill tile arms type B gate. Included from tick.mk.

PROJ_KILL_TILES_TEST := $(OUT)/projectile_kill_tiles_test
PROJ_KILL_TILES_TEST_ASAN := $(OUT)/projectile_kill_tiles_test.asan
PROJ_KILL_TILES_CONF_DIR := $(TICK_CONF_ROOT)/projectile-kill-tiles
PROJ_KILL_TILES_CONFS := $(sort $(wildcard $(PROJ_KILL_TILES_CONF_DIR)/*.conf))

$(PROJ_KILL_TILES_TEST): tests/projectile_kill_tiles_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/projectile_kill_tiles_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_KILL_TILES_TEST_ASAN): tests/projectile_kill_tiles_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/projectile_kill_tiles_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_KILL_TILES_TEST)

.PHONY: tick-accept-projectile-kill-tiles

tick-accept-projectile-kill-tiles: $(TICK_ACCEPT) $(PROJ_KILL_TILES_TEST)
	$(PROJ_KILL_TILES_TEST)
	@if [ -z "$(PROJ_KILL_TILES_CONFS)" ]; then echo "FAIL no projectile-kill-tiles confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_KILL_TILES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-projectile-kill-tiles"
