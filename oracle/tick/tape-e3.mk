# Type E tape-e3 gate (play-1024 slime combat / mine / place).
# Default replay is digest_every 32. Per-tick gold stays on tick-tape-e3-dense.
# Included from tick.mk. Does not edit hellstone/Makefile.

TAPE_E3_CONF_DIR := $(TICK_CONF_ROOT)/tape-e3
TAPE_E3_CONFS := $(sort $(wildcard $(TAPE_E3_CONF_DIR)/*.conf))

.PHONY: tick-accept-tape-e3 tick-tape-e3 tick-tape-e3-dense

tick-tape-e3: $(TICK_TAPE)
	@if [ ! -f $(TICK_CONF_ROOT)/tape-e3/play-1024-d32.conf ]; then echo "FAIL no tape-e3 play-1024-d32 conf"; exit 2; fi
	@here=`pwd`; \
	c=$(TICK_CONF_ROOT)/tape-e3/play-1024-d32.conf; \
	case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
	echo "tick-tape-fast $$abs"; \
	$(TICK_TAPE) --conf "$$abs" || exit 1; \
	echo "PASS tick-tape-e3"

tick-tape-e3-dense: $(TICK_TAPE)
	@if [ ! -f $(TICK_CONF_ROOT)/tape-e3/play-1024.conf ]; then echo "FAIL no tape-e3 play-1024 conf"; exit 2; fi
	@here=`pwd`; \
	c=$(TICK_CONF_ROOT)/tape-e3/play-1024.conf; \
	case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
	echo "tick-tape-fast $$abs"; \
	$(TICK_TAPE) --conf "$$abs" || exit 1; \
	echo "PASS tick-tape-e3-dense"

tick-accept-tape-e3: $(TICK_ACCEPT) tick-tape-e3
	@if [ -z "$(TAPE_E3_CONFS)" ]; then echo "FAIL no tape-e3 confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(TAPE_E3_CONFS); do \
		case "$$c" in *play-1024.conf|*play-1024-d32.conf) continue ;; esac; \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-tape-e3"
