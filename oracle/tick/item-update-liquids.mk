# Item.UpdateItem liquid arms type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

ITEM_UPDATE_LIQUIDS_TEST := $(OUT)/item_update_liquids_test
ITEM_UPDATE_LIQUIDS_TEST_ASAN := $(OUT)/item_update_liquids_test.asan
ITEM_UPDATE_LIQUIDS_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/item-update-liquids)
ITEM_UPDATE_LIQUIDS_CONFS := $(sort $(wildcard $(TICK_CONF_ROOT)/item-update-liquids/*.conf))

$(ITEM_UPDATE_LIQUIDS_TEST): tests/item_update_liquids_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/item/item.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/item_update_liquids_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(ITEM_UPDATE_LIQUIDS_TEST_ASAN): tests/item_update_liquids_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/item/item.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-sign-conversion $(TICK_INC) -o $@ tests/item_update_liquids_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(ITEM_UPDATE_LIQUIDS_TEST)

.PHONY: tick-accept-item-update-liquids

tick-accept-item-update-liquids: $(TICK_ACCEPT) $(ITEM_UPDATE_LIQUIDS_TEST)
	$(ITEM_UPDATE_LIQUIDS_TEST)
	@if [ -z "$(ITEM_UPDATE_LIQUIDS_CONFS)" ]; then \
		echo "FAIL no item-update-liquids confs"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(ITEM_UPDATE_LIQUIDS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-item-update-liquids"
