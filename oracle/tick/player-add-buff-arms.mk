# Player.AddBuff remaining arms, StickyMovement KillTile / honey, ApplyTouchDamage
# Suffocate and KillTile. Included from tick.mk. Does not edit hellstone/Makefile.
# touch.c is already in TICK_DRIVER_LINK from player-touching-tiles.mk.

PLAYER_ADD_BUFF_ARMS_TEST := $(OUT)/player_add_buff_arms_test
PLAYER_ADD_BUFF_ARMS_CONF_DIR := $(TICK_CONF_ROOT)/player-add-buff-arms
PLAYER_ADD_BUFF_ARMS_CONFS := $(sort $(wildcard $(PLAYER_ADD_BUFF_ARMS_CONF_DIR)/*.conf))

$(PLAYER_ADD_BUFF_ARMS_TEST): tests/player_add_buff_arms_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_add_buff_arms_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_ADD_BUFF_ARMS_TEST)

.PHONY: tick-accept-player-add-buff-arms

tick-accept-player-add-buff-arms: $(TICK_ACCEPT) $(PLAYER_ADD_BUFF_ARMS_TEST)
	$(PLAYER_ADD_BUFF_ARMS_TEST)
	@if [ -z "$(PLAYER_ADD_BUFF_ARMS_CONFS)" ]; then echo "FAIL no player-add-buff-arms confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_ADD_BUFF_ARMS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-add-buff-arms"
