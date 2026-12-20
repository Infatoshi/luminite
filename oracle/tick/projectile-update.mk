# Projectile.Update type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_UPDATE_TEST := $(OUT)/projectile_update_test
PROJ_UPDATE_TEST_ASAN := $(OUT)/projectile_update_test.asan
PROJ_UPDATE_CONF_DIR := $(TICK_CONF_ROOT)/projectile-update
PROJ_UPDATE_CONFS := $(sort $(wildcard $(PROJ_UPDATE_CONF_DIR)/*.conf))

$(PROJ_UPDATE_TEST): tests/projectile_update_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/projectile_update_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_UPDATE_TEST_ASAN): tests/projectile_update_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/projectile_update_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_UPDATE_TEST)

.PHONY: tick-accept-projectile-update

tick-accept-projectile-update: $(TICK_ACCEPT) $(PROJ_UPDATE_TEST)
	$(PROJ_UPDATE_TEST)
	@if [ -z "$(PROJ_UPDATE_CONFS)" ]; then echo "FAIL no projectile-update confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_UPDATE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-projectile-update"
