# Projectile AI style 15 (Flail) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE15_TEST := $(OUT)/proj_style15_test
PROJ_STYLE15_TEST_ASAN := $(OUT)/proj_style15_test.asan
PROJ_STYLE15_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style15)
PROJ_STYLE15_CONFS := $(sort $(wildcard $(PROJ_STYLE15_CONF_DIR)/*.conf))

$(PROJ_STYLE15_TEST): tests/proj_style15_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style15_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE15_TEST_ASAN): tests/proj_style15_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style15_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE15_TEST)

.PHONY: tick-accept-proj-style15

tick-accept-proj-style15: $(TICK_ACCEPT) $(PROJ_STYLE15_TEST)
	$(PROJ_STYLE15_TEST)
	@if [ -z "$(PROJ_STYLE15_CONFS)" ]; then echo "FAIL no proj-style15 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE15_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style15"
