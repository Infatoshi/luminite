# Recipe.FindRecipes chest / void-bag / adj-tile / liquid type B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

TICK_DRIVER_LINK += sim/player/find_recipes.c

ITEM_FIND_RECIPES_CONTEXTS_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/item-find-recipes-contexts)

.PHONY: tick-accept-item-find-recipes-contexts

tick-accept-item-find-recipes-contexts: $(TICK_ACCEPT)
	@if [ ! -d "$(ITEM_FIND_RECIPES_CONTEXTS_CONF_DIR)" ]; then \
		echo "FAIL missing $(ITEM_FIND_RECIPES_CONTEXTS_CONF_DIR)"; exit 2; \
	fi
	@found=0; \
	for c in "$(ITEM_FIND_RECIPES_CONTEXTS_CONF_DIR)"/*.conf; do \
		[ -f "$$c" ] || continue; \
		found=1; \
		echo "tick-accept-item-find-recipes-contexts $$c"; \
		$(TICK_ACCEPT) --conf "$$c" || exit 1; \
	done; \
	if [ "$$found" = 0 ]; then echo "FAIL no item-find-recipes-contexts confs"; exit 2; fi
	@echo "PASS tick-accept-item-find-recipes-contexts"
