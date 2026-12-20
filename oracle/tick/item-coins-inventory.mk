# Player.GetItem coin arm / DoCoins type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/coins.c sim/tables/recipes.c

ITEM_COINS_TEST := $(OUT)/item_coins_inventory_test
ITEM_COINS_TEST_ASAN := $(OUT)/item_coins_inventory_test.asan
ITEM_COINS_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/item-coins-inventory)

$(ITEM_COINS_TEST): tests/item_coins_inventory_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/item/item.h include/terraria/player/player.h \
		include/terraria/tick_sim.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/item_coins_inventory_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(ITEM_COINS_TEST_ASAN): tests/item_coins_inventory_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/item/item.h include/terraria/player/player.h \
		include/terraria/tick_sim.h include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-sign-conversion $(TICK_INC) -o $@ tests/item_coins_inventory_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(ITEM_COINS_TEST)

.PHONY: item_coins_inventory_test
item_coins_inventory_test: $(ITEM_COINS_TEST)

.PHONY: tick-accept-item-coins-inventory

tick-accept-item-coins-inventory: $(TICK_ACCEPT) $(ITEM_COINS_TEST)
	$(ITEM_COINS_TEST)
	@if [ ! -d "$(ITEM_COINS_CONF_DIR)" ]; then \
		echo "FAIL missing $(ITEM_COINS_CONF_DIR)"; exit 2; \
	fi
	@found=0; \
	for c in "$(ITEM_COINS_CONF_DIR)"/*.conf; do \
		[ -f "$$c" ] || continue; \
		found=1; \
		echo "tick-accept-item-coins-inventory $$c"; \
		$(TICK_ACCEPT) --conf "$$c" || exit 1; \
	done; \
	if [ "$$found" = 0 ]; then echo "FAIL no item-coins-inventory confs"; exit 2; fi
	@echo "PASS tick-accept-item-coins-inventory"
