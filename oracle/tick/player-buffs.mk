# Player.UpdateBuffs / UpdateLifeRegen / UpdateImmunity.
# UpdateManaRegen lives in player-mana-regen.mk.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/buffs.c sim/tables/buff.c

PLAYER_BUFFS_TEST := $(OUT)/player_buffs_test
PLAYER_BUFFS_TEST_ASAN := $(OUT)/player_buffs_test.asan
PLAYER_BUFFS_CONF_DIR := $(TICK_CONF_ROOT)/player-buffs
PLAYER_BUFFS_CONFS := $(sort $(wildcard $(PLAYER_BUFFS_CONF_DIR)/*.conf))

$(PLAYER_BUFFS_TEST): tests/player_buffs_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/player_buffs_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(PLAYER_BUFFS_TEST_ASAN): tests/player_buffs_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/player/player.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion -Wno-sign-conversion $(TICK_INC) -o $@ \
		tests/player_buffs_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(PLAYER_BUFFS_TEST)

.PHONY: tick-accept-player-buffs

tick-accept-player-buffs: $(TICK_ACCEPT) $(PLAYER_BUFFS_TEST)
	$(PLAYER_BUFFS_TEST)
	@if [ -z "$(PLAYER_BUFFS_CONFS)" ]; then echo "FAIL no player-buffs confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_BUFFS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-buffs"
