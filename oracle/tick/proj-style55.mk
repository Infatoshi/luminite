# Projectile AI style 55 (Flaming Jack) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE55_TEST := $(OUT)/proj_style55_test
PROJ_STYLE55_TEST_ASAN := $(OUT)/proj_style55_test.asan
PROJ_STYLE55_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style55)
PROJ_STYLE55_CONFS := $(sort $(wildcard $(PROJ_STYLE55_CONF_DIR)/*.conf))

$(PROJ_STYLE55_TEST): tests/proj_style55_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style55_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE55_TEST_ASAN): tests/proj_style55_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style55_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE55_TEST)

.PHONY: tick-accept-proj-style55

tick-accept-proj-style55: $(TICK_ACCEPT) $(PROJ_STYLE55_TEST)
	$(PROJ_STYLE55_TEST)
	@if [ -z "$(PROJ_STYLE55_CONFS)" ]; then echo "FAIL no proj-style55 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE55_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style55"
