# Projectile AI style 52 (heal bolt) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE52_TEST := $(OUT)/proj_style52_test
PROJ_STYLE52_TEST_ASAN := $(OUT)/proj_style52_test.asan
PROJ_STYLE52_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style52)
PROJ_STYLE52_CONFS := $(sort $(wildcard $(PROJ_STYLE52_CONF_DIR)/*.conf))

$(PROJ_STYLE52_TEST): tests/proj_style52_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style52_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE52_TEST_ASAN): tests/proj_style52_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style52_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE52_TEST)

.PHONY: tick-accept-proj-style52

tick-accept-proj-style52: $(TICK_ACCEPT) $(PROJ_STYLE52_TEST)
	$(PROJ_STYLE52_TEST)
	@if [ -z "$(PROJ_STYLE52_CONFS)" ]; then echo "FAIL no proj-style52 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE52_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style52"
