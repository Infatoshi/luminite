# Root command surface. Forwards to owners. See SPEC.md.
# Do not invent oracle/train here until those binaries exist.

.PHONY: all test golden assets clean

all:
	$(MAKE) -C hellstone

# Native tests plus the oracle golden replay. Must finish under 180s.
test:
	$(MAKE) -C hellstone test
	$(MAKE) -C verify test
	verify/golden/run.sh

# Replay the committed oracle runs (verify/golden) with the native tick.
golden:
	verify/golden/run.sh

assets:
	$(MAKE) -C cs assets TERRARIA_CONTENT="$(TERRARIA_CONTENT)"

clean:
	$(MAKE) -C hellstone clean
