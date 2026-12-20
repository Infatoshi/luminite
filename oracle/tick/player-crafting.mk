# Recipe.FindRecipes / Recipe.Create / Player.GetItem type B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/crafting.c sim/tables/recipes.c

PLAYER_CRAFTING_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/player-crafting)

.PHONY: tick-accept-player-crafting

tick-accept-player-crafting: $(TICK_ACCEPT)
	@if [ ! -d "$(PLAYER_CRAFTING_CONF_DIR)" ]; then \
		echo "FAIL missing $(PLAYER_CRAFTING_CONF_DIR)"; exit 2; \
	fi
	@found=0; \
	for c in "$(PLAYER_CRAFTING_CONF_DIR)"/*.conf; do \
		[ -f "$$c" ] || continue; \
		found=1; \
		echo "tick-accept-player-crafting $$c"; \
		$(TICK_ACCEPT) --conf "$$c" || exit 1; \
	done; \
	if [ "$$found" = 0 ]; then echo "FAIL no player-crafting confs"; exit 2; fi
	@echo "PASS tick-accept-player-crafting"
