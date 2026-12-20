# Player death / respawn type-B phases. Included from tick.mk.
# Does not edit hellstone/Makefile. death.c is this lane's body.

TICK_DRIVER_LINK += sim/player/death.c

PLAYER_DEATH_RESPAWN_TEST := $(OUT)/player_death_respawn_test
PLAYER_DEATH_RESPAWN_CONF_DIR := $(TICK_CONF_ROOT)/player-death-respawn
PLAYER_DEATH_RESPAWN_CONFS := $(sort $(wildcard $(PLAYER_DEATH_RESPAWN_CONF_DIR)/*.conf))

$(PLAYER_DEATH_RESPAWN_TEST): tests/player_death_respawn_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_death_respawn_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_DEATH_RESPAWN_TEST)

.PHONY: tick-accept-player-death-respawn

tick-accept-player-death-respawn: $(TICK_ACCEPT) $(PLAYER_DEATH_RESPAWN_TEST)
	$(PLAYER_DEATH_RESPAWN_TEST)
	@if [ -z "$(PLAYER_DEATH_RESPAWN_CONFS)" ]; then echo "FAIL no player-death-respawn confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_DEATH_RESPAWN_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-death-respawn"
