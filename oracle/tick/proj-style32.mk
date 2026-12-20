# Projectile AI style 32 (BeachBall) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE32_TEST := $(OUT)/proj_style32_test
PROJ_STYLE32_TEST_ASAN := $(OUT)/proj_style32_test.asan
PROJ_STYLE32_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style32)
PROJ_STYLE32_CONFS := $(sort $(wildcard $(PROJ_STYLE32_CONF_DIR)/*.conf))

$(PROJ_STYLE32_TEST): tests/proj_style32_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style32_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE32_TEST_ASAN): tests/proj_style32_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style32_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE32_TEST)

.PHONY: tick-accept-proj-style32

tick-accept-proj-style32: $(TICK_ACCEPT) $(PROJ_STYLE32_TEST)
	$(PROJ_STYLE32_TEST)
	@if [ -z "$(PROJ_STYLE32_CONFS)" ]; then echo "FAIL no proj-style32 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE32_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style32"
