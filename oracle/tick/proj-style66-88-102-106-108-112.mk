# Projectile AI styles 66, 88, 102, 106, 108, 112 type B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

PROJ_STYLE66_88_102_106_108_112_TEST := $(OUT)/proj_style66_88_102_106_108_112_test
PROJ_STYLE66_88_102_106_108_112_TEST_ASAN := $(OUT)/proj_style66_88_102_106_108_112_test.asan
PROJ_STYLE66_88_102_106_108_112_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style66-88-102-106-108-112)
PROJ_STYLE66_88_102_106_108_112_CONFS := $(sort $(wildcard $(PROJ_STYLE66_88_102_106_108_112_CONF_DIR)/*.conf))

$(PROJ_STYLE66_88_102_106_108_112_TEST): tests/proj_style66_88_102_106_108_112_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/proj_style66_88_102_106_108_112_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PROJ_STYLE66_88_102_106_108_112_TEST_ASAN): tests/proj_style66_88_102_106_108_112_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/projectile/projectile_ai.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/proj_style66_88_102_106_108_112_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PROJ_STYLE66_88_102_106_108_112_TEST)

.PHONY: tick-accept-proj-style66-88-102-106-108-112

tick-accept-proj-style66-88-102-106-108-112: $(TICK_ACCEPT) $(PROJ_STYLE66_88_102_106_108_112_TEST)
	$(PROJ_STYLE66_88_102_106_108_112_TEST)
	@if [ -z "$(PROJ_STYLE66_88_102_106_108_112_CONFS)" ]; then echo "FAIL no proj-style66-88-102-106-108-112 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE66_88_102_106_108_112_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style66-88-102-106-108-112"
