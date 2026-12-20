# NPC death DropMoney gold/platinum, DropHeals, banners, pre-hardmode drop rules.
# Included from tick.mk. Does not edit hellstone/Makefile.
TICK_DRIVER_LINK += sim/tables/prefix.c

NPC_DROP_MONEY_BANNERS_TEST := $(OUT)/npc_drop_money_banners_test
NPC_DROP_MONEY_BANNERS_TEST_ASAN := $(OUT)/npc_drop_money_banners_test.asan
NPC_DROP_MONEY_BANNERS_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/npc-drop-money-banners)
NPC_DROP_MONEY_BANNERS_CONFS := $(sort $(wildcard $(NPC_DROP_MONEY_BANNERS_CONF_DIR)/*.conf))

$(NPC_DROP_MONEY_BANNERS_TEST): tests/npc_drop_money_banners_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/npc/npc.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_drop_money_banners_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

$(NPC_DROP_MONEY_BANNERS_TEST_ASAN): tests/npc_drop_money_banners_test.c $(TICK_DRIVER_SAN_STAMP) \
		include/terraria/npc/npc.h include/terraria/tick_sim.h \
		include/terraria/tick_driver.h $(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(SAN_CFLAGS) -Wno-error=sign-conversion $(TICK_INC) -o $@ tests/npc_drop_money_banners_test.c $(TICK_DRIVER_SAN_OBJS) $(LDLIBS)

test-build: $(NPC_DROP_MONEY_BANNERS_TEST)

.PHONY: tick-accept-npc-drop-money-banners

tick-accept-npc-drop-money-banners: $(TICK_ACCEPT) $(NPC_DROP_MONEY_BANNERS_TEST)
	$(NPC_DROP_MONEY_BANNERS_TEST)
	@if [ -z "$(NPC_DROP_MONEY_BANNERS_CONFS)" ]; then echo "FAIL no npc-drop-money-banners confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_DROP_MONEY_BANNERS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-drop-money-banners"
