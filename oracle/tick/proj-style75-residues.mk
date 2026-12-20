# Projectile AI_075 residue arms type B gate. Included from tick.mk.
# Does not edit hellstone/Makefile.

PROJ_STYLE75_RESIDUES_CONF_DIR := $(abspath $(TICK_CONF_ROOT)/proj-style75-residues)
PROJ_STYLE75_RESIDUES_CONFS := $(sort $(wildcard $(PROJ_STYLE75_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-proj-style75-residues

tick-accept-proj-style75-residues: $(TICK_ACCEPT)
	@if [ -z "$(PROJ_STYLE75_RESIDUES_CONFS)" ]; then echo "FAIL no proj-style75-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PROJ_STYLE75_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-proj-style75-residues"
