# Player.Update_NPCCollision / Player.Hurt type-B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/hurt.c

PLAYER_NPC_COLLISION_TEST := $(OUT)/player_npc_collision_test
PLAYER_NPC_COLLISION_CONF_DIR := $(TICK_CONF_ROOT)/player-npc-collision
PLAYER_NPC_COLLISION_CONFS := $(sort $(wildcard $(PLAYER_NPC_COLLISION_CONF_DIR)/*.conf))

$(PLAYER_NPC_COLLISION_TEST): tests/player_npc_collision_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_npc_collision_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PLAYER_NPC_COLLISION_TEST)

.PHONY: tick-accept-player-npc-collision

tick-accept-player-npc-collision: $(TICK_ACCEPT) $(PLAYER_NPC_COLLISION_TEST)
	$(PLAYER_NPC_COLLISION_TEST)
	@if [ -z "$(PLAYER_NPC_COLLISION_CONFS)" ]; then echo "FAIL no player-npc-collision confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_NPC_COLLISION_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-npc-collision"
