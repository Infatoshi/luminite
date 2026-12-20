# Item.Prefix type B gate. Included from tick.mk.

ITEM_PREFIX_CONF_DIR := $(TICK_CONF_ROOT)/item-prefix
ITEM_PREFIX_CONFS := $(sort $(wildcard $(ITEM_PREFIX_CONF_DIR)/*.conf))

.PHONY: tick-accept-item-prefix

tick-accept-item-prefix: $(TICK_ACCEPT)
	@if [ -z "$(ITEM_PREFIX_CONFS)" ]; then echo "FAIL no item-prefix confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(ITEM_PREFIX_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-item-prefix"
