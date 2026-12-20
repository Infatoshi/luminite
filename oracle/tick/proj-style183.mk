# Projectile AI style 183 (ZoologistStrike) type B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

PROJ_STYLE183_TEST := $(OUT)/proj_style183_test
PROJ_STYLE183_TEST_ASAN := $(OUT)/proj_style183_test.asan
PROJ_STYLE183_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style183)
PROJ_STYLE183_CONFS := $(sort $(wildcard $(PROJ_STYLE183_CONF_DIR)/*.conf))

$(PROJ_STYLE183_TEST): tests/proj_style183_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style183_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE183_TEST_ASAN): tests/proj_style183_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style183_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE183_TEST)

.PHONY: tick-accept-proj-style183

tick-accept-proj-style183: $(TICK_ACCEPT) $(PROJ_STYLE183_TEST)
	$(PROJ_STYLE183_TEST)
	@if [ -z "$(PROJ_STYLE183_CONFS)" ]; then echo "FAIL no proj-style183 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE183_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style183"
