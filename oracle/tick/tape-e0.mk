# Type E tape gate. Included from tick.mk. Does not edit hellstone/Makefile.

TAPE_E0_CONF_DIR := $(TICK_CONF_ROOT)/tape-e0
TAPE_E0_CONFS := $(sort $(wildcard $(TAPE_E0_CONF_DIR)/*.conf))

.PHONY: tick-accept-tape-e0 tick-tape-e0

tick-accept-tape-e0: tick-tape-e0

tick-tape-e0: $(TICK_TAPE)
	@if [ -z "$(TAPE_E0_CONFS)" ]; then echo "FAIL no tape-e0 confs"; exit 2; fi
	@here=`pwd`; rc=0; \
	for c in $(TAPE_E0_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-tape-fast $$abs"; \
		$(TICK_TAPE) --conf "$$abs" || rc=1; \
	done; \
	if [ $$rc -eq 0 ]; then echo "PASS tick-tape-e0"; else echo "FAIL tick-tape-e0"; exit 1; fi
