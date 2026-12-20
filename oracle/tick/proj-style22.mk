# Projectile AI style 22 (IceRod frost block) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE22_TEST := $(OUT)/proj_style22_test
PROJ_STYLE22_TEST_ASAN := $(OUT)/proj_style22_test.asan
PROJ_STYLE22_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style22)
PROJ_STYLE22_CONFS := $(sort $(wildcard $(PROJ_STYLE22_CONF_DIR)/*.conf))

$(PROJ_STYLE22_TEST): tests/proj_style22_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style22_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE22_TEST_ASAN): tests/proj_style22_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style22_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE22_TEST)

.PHONY: tick-accept-proj-style22

tick-accept-proj-style22: $(TICK_ACCEPT) $(PROJ_STYLE22_TEST)
	$(PROJ_STYLE22_TEST)
	@if [ -z "$(PROJ_STYLE22_CONFS)" ]; then echo "FAIL no proj-style22 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE22_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style22"
