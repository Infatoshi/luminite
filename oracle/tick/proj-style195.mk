# Projectile AI style 195 (Jim's Drone) type B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

PROJ_STYLE195_TEST := $(OUT)/proj_style195_test
PROJ_STYLE195_TEST_ASAN := $(OUT)/proj_style195_test.asan
PROJ_STYLE195_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style195)
PROJ_STYLE195_CONFS := $(sort $(wildcard $(PROJ_STYLE195_CONF_DIR)/*.conf))

$(PROJ_STYLE195_TEST): tests/proj_style195_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style195_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE195_TEST_ASAN): tests/proj_style195_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style195_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE195_TEST)

.PHONY: tick-accept-proj-style195

tick-accept-proj-style195: $(TICK_ACCEPT) $(PROJ_STYLE195_TEST)
	$(PROJ_STYLE195_TEST)
	@if [ -z "$(PROJ_STYLE195_CONFS)" ]; then echo "FAIL no proj-style195 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE195_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style195"
