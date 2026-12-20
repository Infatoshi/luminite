# Player.Update rope / pulley type-B phase. Included from tick.mk.
# Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/rope.c

PLAYER_ROPE_TEST := $(OUT)/player_rope_climb_test
PLAYER_ROPE_TEST_ASAN := $(OUT)/player_rope_climb_test.asan
PLAYER_ROPE_CONF_DIR := $(TICK_CONF_ROOT)/player-rope-climb
PLAYER_ROPE_CONFS := $(sort $(wildcard $(PLAYER_ROPE_CONF_DIR)/*.conf))

$(PLAYER_ROPE_TEST): tests/player_rope_climb_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_rope_climb_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PLAYER_ROPE_TEST_ASAN): tests/player_rope_climb_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) $(TICK_INC) -o $@ tests/player_rope_climb_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

.PHONY: player_rope_climb_test
player_rope_climb_test: $(PLAYER_ROPE_TEST)

test-build: $(PLAYER_ROPE_TEST)

.PHONY: tick-accept-player-rope-climb
tick-accept-player-rope-climb: $(TICK_ACCEPT) $(PLAYER_ROPE_TEST)
	$(PLAYER_ROPE_TEST)
	@if [ -z "$(PLAYER_ROPE_CONFS)" ]; then echo "FAIL no player-rope-climb confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ROPE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-rope-climb"
