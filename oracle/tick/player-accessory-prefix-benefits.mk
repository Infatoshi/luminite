# Player.UpdateEquips accessory prefixes and remaining ApplyEquipFunctional arms.
# Included from tick.mk. equips.c is already in TICK_DRIVER_LINK.

PLAYER_ACCESSORY_PREFIX_BENEFITS_CONF_DIR := $(TICK_CONF_ROOT)/player-accessory-prefix-benefits
PLAYER_ACCESSORY_PREFIX_BENEFITS_CONFS := $(sort $(wildcard $(PLAYER_ACCESSORY_PREFIX_BENEFITS_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-accessory-prefix-benefits

tick-accept-player-accessory-prefix-benefits: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_ACCESSORY_PREFIX_BENEFITS_CONFS)" ]; then \
		echo "FAIL no player-accessory-prefix-benefits confs"; exit 2; \
	fi
	@here=`pwd`; \
	for c in $(PLAYER_ACCESSORY_PREFIX_BENEFITS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-accessory-prefix-benefits"
