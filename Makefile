# Root command surface. Forwards to owners. See SPEC.md.
# Do not invent oracle/train here until those binaries exist.

.PHONY: arena-host all test assets clean

all:
	$(MAKE) -C hellstone

# Short native unit tests only. Must finish under 180s.
test:
	$(MAKE) -C hellstone test
	$(MAKE) -C verify test

assets:
	$(MAKE) -C cs assets TERRARIA_CONTENT="$(TERRARIA_CONTENT)"

clean:
	$(MAKE) -C hellstone clean

# The arena's CPU-only build (slim headers, parity, parity_ks) against this
# tree's hellstone; no CUDA. stardust/arena/build_host.sh.
arena-host:
	bash stardust/arena/build_host.sh
