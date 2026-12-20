# Type E tape-e1 gate (idle-64 continuation of tape-e0).
# Included from tick.mk. Does not edit hellstone/Makefile.

TAPE_E1_CONF_DIR := $(TICK_CONF_ROOT)/tape-e1
TAPE_E1_CONFS := $(sort $(wildcard $(TAPE_E1_CONF_DIR)/*.conf))

.PHONY: tick-accept-tape-e1 tick-tape-e1

tick-accept-tape-e1: tick-tape-e1

tick-tape-e1: $(TICK_TAPE)
	@if [ -z "$(TAPE_E1_CONFS)" ]; then echo "FAIL no tape-e1 confs"; exit 2; fi
	@here=`pwd`; rc=0; \
	for c in $(TAPE_E1_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-tape-fast $$abs"; \
		$(TICK_TAPE) --conf "$$abs" || rc=1; \
	done; \
	if [ $$rc -eq 0 ]; then echo "PASS tick-tape-e1"; else echo "FAIL tick-tape-e1"; exit 1; fi
