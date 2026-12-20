# Player.GrabItems / PickupItem / GetItem type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

ITEM_PICKUP_TEST := $(OUT)/item_pickup_test
ITEM_PICKUP_TEST_ASAN := $(OUT)/item_pickup_test.asan
ITEM_PICKUP_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/item-pickup)

$(ITEM_PICKUP_TEST): tests/item_pickup_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/item/item.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/item_pickup_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(ITEM_PICKUP_TEST_ASAN): tests/item_pickup_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/item/item.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-sign-conversion $(TICK_INC) -o $@ tests/item_pickup_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(ITEM_PICKUP_TEST)

.PHONY: tick-accept-item-pickup

tick-accept-item-pickup: $(TICK_ACCEPT) $(ITEM_PICKUP_TEST)
	$(ITEM_PICKUP_TEST)
	@if [ ! -d "$(ITEM_PICKUP_CONF_DIR)" ]; then \
		echo "FAIL missing $(ITEM_PICKUP_CONF_DIR)"; exit 2; \
	fi
	@found=0; \
	for c in "$(ITEM_PICKUP_CONF_DIR)"/*.conf; do \
		[ -f "$$c" ] || continue; \
		found=1; \
		echo "tick-accept-item-pickup $$c"; \
		$(TICK_ACCEPT) --conf "$$c" || exit 1; \
	done; \
	if [ "$$found" = 0 ]; then echo "FAIL no item-pickup confs"; exit 2; fi
	@echo "PASS tick-accept-item-pickup"
