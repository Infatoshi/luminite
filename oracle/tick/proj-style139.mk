# Projectile AI style 139 (DD2ExplosiveTrapExplosion) type B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

PROJ_STYLE139_TEST := $(OUT)/proj_style139_test
PROJ_STYLE139_TEST_ASAN := $(OUT)/proj_style139_test.asan
PROJ_STYLE139_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style139)
PROJ_STYLE139_CONFS := $(sort $(wildcard $(PROJ_STYLE139_CONF_DIR)/*.conf))

$(PROJ_STYLE139_TEST): tests/proj_style139_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style139_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE139_TEST_ASAN): tests/proj_style139_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style139_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE139_TEST)

.PHONY: tick-accept-proj-style139

tick-accept-proj-style139: $(TICK_ACCEPT) $(PROJ_STYLE139_TEST)
	$(PROJ_STYLE139_TEST)
	@if [ -z "$(PROJ_STYLE139_CONFS)" ]; then echo "FAIL no proj-style139 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE139_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style139"
