# Remaining Player.PickupItem / GetItem arms: hearts, stars, mana clover,
# nebula, void vault, ItemSpaceForCofveve. Included from tick.mk.

ITEM_PICKUP_SPECIALS_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/item-pickup-specials)

.PHONY: tick-accept-item-pickup-specials

tick-accept-item-pickup-specials: $(TICK_ACCEPT)
	@if [ ! -d "$(ITEM_PICKUP_SPECIALS_CONF_DIR)" ]; then \
		echo "FAIL missing $(ITEM_PICKUP_SPECIALS_CONF_DIR)"; exit 2; \
	fi
	@found=0; \
	for c in "$(ITEM_PICKUP_SPECIALS_CONF_DIR)"/*.conf; do \
		[ -f "$$c" ] || continue; \
		found=1; \
		echo "tick-accept-item-pickup-specials $$c"; \
		$(TICK_ACCEPT) --conf "$$c" || exit 1; \
	done; \
	if [ "$$found" = 0 ]; then echo "FAIL no item-pickup-specials confs"; exit 2; fi
	@echo "PASS tick-accept-item-pickup-specials"
