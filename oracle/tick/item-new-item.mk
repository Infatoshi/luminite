# Item.NewItem + stacking type B gate. Included from tick.mk.

ITEM_NEW_ITEM_TEST := $(OUT)/item_new_test
ITEM_NEW_ITEM_TEST_ASAN := $(OUT)/item_new_test.asan
ITEM_NEW_ITEM_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/item-new-item)
ITEM_NEW_ITEM_CONFS := $(sort $(wildcard $(ITEM_NEW_ITEM_CONF_DIR)/*.conf))

$(ITEM_NEW_ITEM_TEST): tests/item_new_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/item/item.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/item_new_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(ITEM_NEW_ITEM_TEST_ASAN): tests/item_new_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/item/item.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-sign-conversion $(TICK_INC) -o $@ tests/item_new_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(ITEM_NEW_ITEM_TEST)

.PHONY: tick-accept-item-new-item

tick-accept-item-new-item: $(TICK_ACCEPT) $(ITEM_NEW_ITEM_TEST)
	$(ITEM_NEW_ITEM_TEST)
	@if [ -z "$(ITEM_NEW_ITEM_CONFS)" ]; then echo "FAIL no item-new-item confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(ITEM_NEW_ITEM_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-item-new-item"
