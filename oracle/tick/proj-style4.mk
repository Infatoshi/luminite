# Projectile AI style 4 (Vilethorn) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE4_TEST := $(OUT)/proj_style4_test
PROJ_STYLE4_TEST_ASAN := $(OUT)/proj_style4_test.asan
PROJ_STYLE4_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style4)
PROJ_STYLE4_CONFS := $(sort $(wildcard $(PROJ_STYLE4_CONF_DIR)/*.conf))

$(PROJ_STYLE4_TEST): tests/proj_style4_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style4_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE4_TEST_ASAN): tests/proj_style4_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style4_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE4_TEST)

.PHONY: tick-accept-proj-style4

tick-accept-proj-style4: $(TICK_ACCEPT) $(PROJ_STYLE4_TEST)
	$(PROJ_STYLE4_TEST)
	@if [ -z "$(PROJ_STYLE4_CONFS)" ]; then echo "FAIL no proj-style4 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE4_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style4"
