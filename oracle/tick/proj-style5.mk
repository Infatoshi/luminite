# Projectile AI style 5 (FallingStar) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE5_TEST := $(OUT)/proj_style5_test
PROJ_STYLE5_TEST_ASAN := $(OUT)/proj_style5_test.asan
PROJ_STYLE5_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style5)
PROJ_STYLE5_CONFS := $(sort $(wildcard $(PROJ_STYLE5_CONF_DIR)/*.conf))

$(PROJ_STYLE5_TEST): tests/proj_style5_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style5_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE5_TEST_ASAN): tests/proj_style5_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style5_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE5_TEST)

.PHONY: tick-accept-proj-style5

tick-accept-proj-style5: $(TICK_ACCEPT) $(PROJ_STYLE5_TEST)
	$(PROJ_STYLE5_TEST)
	@if [ -z "$(PROJ_STYLE5_CONFS)" ]; then echo "FAIL no proj-style5 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE5_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style5"
