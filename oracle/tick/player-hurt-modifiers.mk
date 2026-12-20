# Player.Hurt remaining arms / Update_NPCCollision type-B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.
# hurt.c is already linked from player-npc-collision.mk.

PLAYER_HURT_MODIFIERS_TEST := $(OUT)/player_hurt_modifiers_test
PLAYER_HURT_MODIFIERS_CONF_DIR := $(TICK_CONF_ROOT)/player-hurt-modifiers
PLAYER_HURT_MODIFIERS_CONFS := $(sort $(wildcard $(PLAYER_HURT_MODIFIERS_CONF_DIR)/*.conf))

$(PLAYER_HURT_MODIFIERS_TEST): tests/player_hurt_modifiers_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_hurt_modifiers_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_HURT_MODIFIERS_TEST)

.PHONY: tick-accept-player-hurt-modifiers

tick-accept-player-hurt-modifiers: $(TICK_ACCEPT) $(PLAYER_HURT_MODIFIERS_TEST)
	$(PLAYER_HURT_MODIFIERS_TEST)
	@if [ -z "$(PLAYER_HURT_MODIFIERS_CONFS)" ]; then echo "FAIL no player-hurt-modifiers confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_HURT_MODIFIERS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-hurt-modifiers"
