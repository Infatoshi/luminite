# Item.UpdateItem remaining arms: monster coin pickup, despawn, no-gravity,
# shimmer, conveyor. Included from tick.mk.

ITEM_MONSTER_PICKUP_DESPAWN_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/item-monster-pickup-despawn)

.PHONY: tick-accept-item-monster-pickup-despawn

tick-accept-item-monster-pickup-despawn: $(TICK_ACCEPT)
	@if [ ! -d "$(ITEM_MONSTER_PICKUP_DESPAWN_CONF_DIR)" ]; then \
		echo "FAIL missing $(ITEM_MONSTER_PICKUP_DESPAWN_CONF_DIR)"; exit 2; \
	fi
	@found=0; \
	for c in "$(ITEM_MONSTER_PICKUP_DESPAWN_CONF_DIR)"/*.conf; do \
		[ -f "$$c" ] || continue; \
		found=1; \
		echo "tick-accept-item-monster-pickup-despawn $$c"; \
		$(TICK_ACCEPT) --conf "$$c" || exit 1; \
	done; \
	if [ "$$found" = 0 ]; then echo "FAIL no item-monster-pickup-despawn confs"; exit 2; fi
	@echo "PASS tick-accept-item-monster-pickup-despawn"
