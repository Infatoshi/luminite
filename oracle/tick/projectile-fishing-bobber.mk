# Projectile AI style 61 (fishing bobber) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE61_TEST := $(OUT)/proj_style61_test
PROJ_STYLE61_TEST_ASAN := $(OUT)/proj_style61_test.asan
PROJ_STYLE61_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/projectile-fishing-bobber)
PROJ_STYLE61_CONFS := $(sort $(wildcard $(PROJ_STYLE61_CONF_DIR)/*.conf))

$(PROJ_STYLE61_TEST): tests/proj_style61_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style61_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE61_TEST_ASAN): tests/proj_style61_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style61_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE61_TEST)

.PHONY: tick-accept-projectile-fishing-bobber

tick-accept-projectile-fishing-bobber: $(TICK_ACCEPT) $(PROJ_STYLE61_TEST)
	$(PROJ_STYLE61_TEST)
	@if [ -z "$(PROJ_STYLE61_CONFS)" ]; then echo "FAIL no projectile-fishing-bobber confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE61_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-projectile-fishing-bobber"
