# NPC.UpdateNPC buff block. Included from tick.mk.
# Does not edit hellstone/Makefile.

NPC_BUFFS_CONF_DIR := $(TICK_CONF_ROOT)/npc-buffs
NPC_BUFFS_CONFS := $(sort $(wildcard $(NPC_BUFFS_CONF_DIR)/*.conf))

.PHONY: tick-accept-npc-buffs

tick-accept-npc-buffs: $(TICK_ACCEPT)
	@if [ -z "$(NPC_BUFFS_CONFS)" ]; then echo "FAIL no npc-buffs confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_BUFFS_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-buffs"
