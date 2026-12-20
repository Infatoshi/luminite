# Type E dense-digest tape gate (v2, digest_every 12, no wall budget).
# Included from tick.mk. Does not edit hellstone/Makefile.

TAPE_E0_DENSE_CONF_DIR := $(TICK_CONF_ROOT)/tape-e0-dense
TAPE_E0_DENSE_CONFS := $(sort $(wildcard $(TAPE_E0_DENSE_CONF_DIR)/*.conf))

.PHONY: tick-accept-tape-e0-dense tick-tape-e0-dense

tick-accept-tape-e0-dense: tick-tape-e0-dense

tick-tape-e0-dense: $(TICK_TAPE)
	@if [ -z "$(TAPE_E0_DENSE_CONFS)" ]; then echo "FAIL no tape-e0-dense confs"; exit 2; fi
	@here=`pwd`; rc=0; \
	for c in $(TAPE_E0_DENSE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-tape-fast $$abs"; \
		$(TICK_TAPE) --conf "$$abs" || rc=1; \
	done; \
	if [ $$rc -eq 0 ]; then echo "PASS tick-tape-e0-dense"; else echo "FAIL tick-tape-e0-dense"; exit 1; fi
