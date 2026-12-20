# Player.UpdateEquips / UpdateArmorSets. Included from tick.mk.

TICK_DRIVER_LINK += sim/player/equips.c

PLAYER_UPDATE_EQUIPS_TEST := $(OUT)/player_update_equips_test
PLAYER_UPDATE_EQUIPS_CONF_DIR := $(TICK_CONF_ROOT)/player-update-equips
PLAYER_UPDATE_EQUIPS_CONFS := $(sort $(wildcard $(PLAYER_UPDATE_EQUIPS_CONF_DIR)/*.conf))

$(PLAYER_UPDATE_EQUIPS_TEST): tests/player_update_equips_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_update_equips_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_UPDATE_EQUIPS_TEST)

.PHONY: tick-accept-player-update-equips

tick-accept-player-update-equips: $(TICK_ACCEPT) $(PLAYER_UPDATE_EQUIPS_TEST)
	$(PLAYER_UPDATE_EQUIPS_TEST)
	@if [ -z "$(PLAYER_UPDATE_EQUIPS_CONFS)" ]; then echo "FAIL no player-update-equips confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_UPDATE_EQUIPS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-update-equips"
