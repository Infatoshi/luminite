# Player.UpdateLifeRegen / UpdateManaRegen type-B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += src/player/regen.c

PLAYER_LIFE_REGEN_TEST := $(OUT)/player_life_regen_test
PLAYER_LIFE_REGEN_TEST_ASAN := $(OUT)/player_life_regen_test.asan
PLAYER_LIFE_REGEN_CONF_DIR := tick/confs/player-life-regen
PLAYER_LIFE_REGEN_CONFS := $(sort $(wildcard $(PLAYER_LIFE_REGEN_CONF_DIR)/*.conf))

$(PLAYER_LIFE_REGEN_TEST): tests/player_life_regen_test.c $(TICK_DRIVER_LINK) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_life_regen_test.c $(TICK_DRIVER_LINK) $(LDLIBS)

$(PLAYER_LIFE_REGEN_TEST_ASAN): tests/player_life_regen_test.c $(TICK_DRIVER_LINK) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ \
		tests/player_life_regen_test.c $(TICK_DRIVER_LINK) $(LDLIBS)

test-build: $(PLAYER_LIFE_REGEN_TEST)

.PHONY: tick-accept-player-life-regen

tick-accept-player-life-regen: $(TICK_ACCEPT) $(PLAYER_LIFE_REGEN_TEST)
	$(PLAYER_LIFE_REGEN_TEST)
	@if [ -z "$(PLAYER_LIFE_REGEN_CONFS)" ]; then echo "FAIL no player-life-regen confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_LIFE_REGEN_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-life-regen"
