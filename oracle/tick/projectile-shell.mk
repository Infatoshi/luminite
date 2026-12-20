# Shared projectile shell type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_SHELL_TEST := $(OUT)/projectile_shell_test
PROJ_SHELL_TEST_ASAN := $(OUT)/projectile_shell_test.asan
PROJ_SHELL_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/projectile-shell)
PROJ_SHELL_CONFS := $(sort $(wildcard $(PROJ_SHELL_CONF_DIR)/*.conf))

$(PROJ_SHELL_TEST): tests/projectile_shell_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/projectile_shell_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_SHELL_TEST_ASAN): tests/projectile_shell_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/projectile_shell_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_SHELL_TEST)

.PHONY: tick-accept-projectile-shell

tick-accept-projectile-shell: $(TICK_ACCEPT) $(PROJ_SHELL_TEST)
	$(PROJ_SHELL_TEST)
	@if [ -z "$(PROJ_SHELL_CONFS)" ]; then echo "FAIL no projectile-shell confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_SHELL_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-projectile-shell"
