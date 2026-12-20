# Projectile AI style 157 (SharpTears) type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE157_TEST := $(OUT)/proj_style157_test
PROJ_STYLE157_TEST_ASAN := $(OUT)/proj_style157_test.asan
PROJ_STYLE157_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style157)
PROJ_STYLE157_CONFS := $(sort $(wildcard $(PROJ_STYLE157_CONF_DIR)/*.conf))

$(PROJ_STYLE157_TEST): tests/proj_style157_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style157_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE157_TEST_ASAN): tests/proj_style157_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style157_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE157_TEST)

.PHONY: tick-accept-proj-style157

tick-accept-proj-style157: $(TICK_ACCEPT) $(PROJ_STYLE157_TEST)
	$(PROJ_STYLE157_TEST)
	@if [ -z "$(PROJ_STYLE157_CONFS)" ]; then echo "FAIL no proj-style157 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE157_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style157"
