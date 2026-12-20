# Projectile AI style 124 (FloatInFrontPet) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE124_TEST := $(OUT)/proj_style124_test
PROJ_STYLE124_TEST_ASAN := $(OUT)/proj_style124_test.asan
PROJ_STYLE124_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style124)
PROJ_STYLE124_CONFS := $(sort $(wildcard $(PROJ_STYLE124_CONF_DIR)/*.conf))

$(PROJ_STYLE124_TEST): tests/proj_style124_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style124_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE124_TEST_ASAN): tests/proj_style124_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style124_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE124_TEST)

.PHONY: tick-accept-proj-style124

tick-accept-proj-style124: $(TICK_ACCEPT) $(PROJ_STYLE124_TEST)
	$(PROJ_STYLE124_TEST)
	@if [ -z "$(PROJ_STYLE124_CONFS)" ]; then echo "FAIL no proj-style124 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE124_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style124"
