# Remaining hostile Projectile.Damage player-hit arms type-B gate.
# Included from tick.mk. Does not edit hellstone/Makefile.
# projectile_shell.c and hurt.c are already linked.

PROJ_HOSTILE_HIT_RESIDUES_TEST := $(OUT)/projectile_hostile_hit_residues_test
PROJ_HOSTILE_HIT_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/projectile-hostile-hit-residues
PROJ_HOSTILE_HIT_RESIDUES_CONFS := $(sort $(wildcard $(PROJ_HOSTILE_HIT_RESIDUES_CONF_DIR)/*.conf))

$(PROJ_HOSTILE_HIT_RESIDUES_TEST): tests/projectile_hostile_hit_residues_test.c $(TICK_DRIVER_STAMP) \
		include/terraria/projectile/projectile.h include/terraria/player/player.h \
		include/terraria/tick_driver.h \
		$(TICK_SCHEMA_INC) $(TICK_SIM_INC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(TICK_INC) -o $@ tests/projectile_hostile_hit_residues_test.c $(TICK_DRIVER_OBJS) $(LDLIBS)

test-build: $(PROJ_HOSTILE_HIT_RESIDUES_TEST)

.PHONY: tick-accept-projectile-hostile-hit-residues

tick-accept-projectile-hostile-hit-residues: $(TICK_ACCEPT) $(PROJ_HOSTILE_HIT_RESIDUES_TEST)
	$(PROJ_HOSTILE_HIT_RESIDUES_TEST)
	@if [ -z "$(PROJ_HOSTILE_HIT_RESIDUES_CONFS)" ]; then echo "FAIL no projectile-hostile-hit-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_HOSTILE_HIT_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-projectile-hostile-hit-residues"
