# Type B gates for tape-e2 ports. Included from tick.mk.

TAPE_E2_CONF_DIR := $(TICK_CONF_ROOT)/tape-e2
TAPE_E2_CONFS := $(sort $(wildcard $(TAPE_E2_CONF_DIR)/*.conf))

.PHONY: tick-accept-tape-e2

tick-accept-tape-e2: $(TICK_ACCEPT)
	@if [ -z "$(TAPE_E2_CONFS)" ]; then echo "FAIL no tape-e2 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(TAPE_E2_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-tape-e2"
