# Projectile.Kill / Update tail residue Type B gate. Included from tick.mk.

PROJ_KILL_UPDATE_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/projectile-kill-update-residues
PROJ_KILL_UPDATE_RESIDUES_CONFS := $(sort $(wildcard $(PROJ_KILL_UPDATE_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-projectile-kill-update-residues

tick-accept-projectile-kill-update-residues: $(TICK_ACCEPT)
	@if [ -z "$(PROJ_KILL_UPDATE_RESIDUES_CONFS)" ]; then echo "FAIL no projectile-kill-update-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_KILL_UPDATE_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-projectile-kill-update-residues"
