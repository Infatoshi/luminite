# Projectile AI style 26 (pets / light pets) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE26_TEST := $(OUT)/proj_style26_test
PROJ_STYLE26_TEST_ASAN := $(OUT)/proj_style26_test.asan
PROJ_STYLE26_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style26)
PROJ_STYLE26_CONFS := $(sort $(wildcard $(PROJ_STYLE26_CONF_DIR)/*.conf))

$(PROJ_STYLE26_TEST): tests/proj_style26_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style26_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE26_TEST_ASAN): tests/proj_style26_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style26_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE26_TEST)

.PHONY: tick-accept-proj-style26

tick-accept-proj-style26: $(TICK_ACCEPT) $(PROJ_STYLE26_TEST)
	$(PROJ_STYLE26_TEST)
	@if [ -z "$(PROJ_STYLE26_CONFS)" ]; then echo "FAIL no proj-style26 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE26_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style26"
