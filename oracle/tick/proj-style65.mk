# Projectile AI style 65 (Sharknado bolt) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE65_TEST := $(OUT)/proj_style65_test
PROJ_STYLE65_TEST_ASAN := $(OUT)/proj_style65_test.asan
PROJ_STYLE65_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style65)
PROJ_STYLE65_CONFS := $(sort $(wildcard $(PROJ_STYLE65_CONF_DIR)/*.conf))

$(PROJ_STYLE65_TEST): tests/proj_style65_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style65_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE65_TEST_ASAN): tests/proj_style65_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style65_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE65_TEST)

.PHONY: tick-accept-proj-style65

tick-accept-proj-style65: $(TICK_ACCEPT) $(PROJ_STYLE65_TEST)
	$(PROJ_STYLE65_TEST)
	@if [ -z "$(PROJ_STYLE65_CONFS)" ]; then echo "FAIL no proj-style65 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE65_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style65"
