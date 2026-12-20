# Player movement type-B phases. Included from tick.mk after TICK_DRIVER_LINK.
# Do not edit hellstone/Makefile from this lane.

TICK_PLAYER_SRCS := sim/player/player_update.c sim/player/movement.c
TICK_DRIVER_LINK += $(TICK_PLAYER_SRCS) sim/numeric/numeric.c

PLAYER_MOVEMENT_TEST := $(OUT)/player_movement_test
PLAYER_MOVEMENT_TEST_ASAN := $(OUT)/player_movement_test.asan
PLAYER_MOVEMENT_CONFS := $(sort $(wildcard $(TICK_CONF_ROOT)/player-movement/*.conf))

$(PLAYER_MOVEMENT_TEST): tests/player_movement_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_movement_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PLAYER_MOVEMENT_TEST_ASAN): tests/player_movement_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) $(TICK_INC) -o $@ tests/player_movement_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

.PHONY: player_movement_test
player_movement_test: $(PLAYER_MOVEMENT_TEST)

test-build: $(PLAYER_MOVEMENT_TEST)

.PHONY: tick-accept-player-movement
tick-accept-player-movement: $(TICK_ACCEPT) $(TICK_ACCEPT_ASAN) $(PLAYER_MOVEMENT_TEST) \
		$(PLAYER_MOVEMENT_TEST_ASAN)
	$(PLAYER_MOVEMENT_TEST)
	@if [ -z "$(PLAYER_MOVEMENT_CONFS)" ]; then \
		echo "FAIL no $(TICK_CONF_ROOT)/player-movement/*.conf"; exit 2; \
	fi
	@for c in $(PLAYER_MOVEMENT_CONFS); do \
		abs="$(CURDIR)/$$c"; \
		echo "ACCEPT $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(PLAYER_MOVEMENT_TEST_ASAN)
	@for c in $(PLAYER_MOVEMENT_CONFS); do \
		abs="$(CURDIR)/$$c"; \
		echo "ACCEPT-ASAN $$abs"; \
		ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
		UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
			$(TICK_ACCEPT_ASAN) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-movement"
