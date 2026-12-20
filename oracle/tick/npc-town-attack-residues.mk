# Town NPC AI_007 residue Type B gate. Included from tick.mk.

NPC_TOWN_ATTACK_RESIDUES_TEST := $(OUT)/npc_town_attack_residues_test
NPC_TOWN_ATTACK_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/npc-town-attack-residues
NPC_TOWN_ATTACK_RESIDUES_CONFS := $(sort $(wildcard $(NPC_TOWN_ATTACK_RESIDUES_CONF_DIR)/*.conf))

$(NPC_TOWN_ATTACK_RESIDUES_TEST): tests/npc_town_attack_residues_test.c $(NPC_TICK_SRCS) \
		include/terraria/npc/npc.h include/terraria/npc/npc_ai.h \
		$(TICK_DRIVER_STAMP)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/npc_town_attack_residues_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(NPC_TOWN_ATTACK_RESIDUES_TEST)

.PHONY: tick-accept-npc-town-attack-residues

tick-accept-npc-town-attack-residues: $(TICK_ACCEPT) $(NPC_TOWN_ATTACK_RESIDUES_TEST)
	$(NPC_TOWN_ATTACK_RESIDUES_TEST)
	@if [ -z "$(NPC_TOWN_ATTACK_RESIDUES_CONFS)" ]; then echo "FAIL no npc-town-attack-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(NPC_TOWN_ATTACK_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-npc-town-attack-residues"
