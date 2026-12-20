# Remaining Mount.SetMount / Dismount / CheckMountBuff / UpdateEffects /
# UpdateFrame / DoSpawnDust and Player.Update mount run-speed, drill,
# landing, and jump-height arms beyond Rudolph, Bunny, and Slime.
# Included from tick.mk. Does not edit hellstone/Makefile.
# mount.c is already linked from player-mounts.mk.

PLAYER_MOUNT_RESIDUES_CONF_DIR := $(TICK_CONF_ROOT)/player-mount-residues
PLAYER_MOUNT_RESIDUES_CONFS := $(sort $(wildcard $(PLAYER_MOUNT_RESIDUES_CONF_DIR)/*.conf))

.PHONY: tick-accept-player-mount-residues

tick-accept-player-mount-residues: $(TICK_ACCEPT)
	@if [ -z "$(PLAYER_MOUNT_RESIDUES_CONFS)" ]; then echo "FAIL no player-mount-residues confs"; exit 2; fi
	@here=`pwd`; \
	for c in $(PLAYER_MOUNT_RESIDUES_CONFS); do \
		case "$$c" in /*) abs="$$c" ;; *) abs="$$here/$$c" ;; esac; \
		echo "tick-accept-fast $$abs"; \
		$(TICK_ACCEPT) --conf "$$abs" || exit 1; \
	done
	@echo "PASS tick-accept-player-mount-residues"
