# Duke Fishron aiStyle 69 enrage / phase-change Type B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.

NPC_STYLE69_DUKE_ENRAGE_CONF_DIR := $(TICK_CONF_ROOT)/npc-style69-duke-enrage
NPC_STYLE69_DUKE_ENRAGE_CONFS := $(sort $(wildcard $(NPC_STYLE69_DUKE_ENRAGE_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-style69-duke-enrage

tick-accept-npc-style69-duke-enrage: $(TICK_ACCEPT)
	@if [ -z "$(NPC_STYLE69_DUKE_ENRAGE_CONFS)" ]; then echo "FAIL no npc-style69-duke-enrage confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_STYLE69_DUKE_ENRAGE_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-style69-duke-enrage"
