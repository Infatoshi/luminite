# Item.UpdateItem type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

ITEM_UPDATE_TEST := $(OUT)/item_update_test
ITEM_UPDATE_TEST_ASAN := $(OUT)/item_update_test.asan
ITEM_UPDATE_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/item-update)

$(ITEM_UPDATE_TEST): tests/item_update_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/item/item.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/item_update_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(ITEM_UPDATE_TEST_ASAN): tests/item_update_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/item/item.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-sign-conversion $(TICK_INC) -o $@ tests/item_update_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(ITEM_UPDATE_TEST)

.PHONY: tick-accept-item-update

tick-accept-item-update: $(TICK_ACCEPT) $(ITEM_UPDATE_TEST)
	$(ITEM_UPDATE_TEST)
	@if [ ! -d "$(ITEM_UPDATE_CONF_DIR)" ]; then \
		echo "FAIL missing $(ITEM_UPDATE_CONF_DIR)"; exit 2; \
	fi
	@found=0; \
	for c in "$(ITEM_UPDATE_CONF_DIR)"/*.conf; do \
		[ -f "$$c" ] || continue; \
		found=1; \
		echo "tick-accept-item-update $$c"; \
		$(TICK_ACCEPT) --conf "$$c" || exit 1; \
	done; \
	if [ "$$found" = 0 ]; then echo "FAIL no item-update confs"; exit 2; fi
	@echo "PASS tick-accept-item-update"
