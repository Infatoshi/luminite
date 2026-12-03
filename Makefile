# Root command surface. Forwards to owners. See SPEC.md.
# Do not invent oracle/train here until those binaries exist.

.PHONY: all test golden assets clean

all:
	$(MAKE) -C hellstone

# Native tests plus the oracle golden replay. Must finish under 180s.
# testdata.sh first unpacks the small oracle inputs the tests read into out/
# (it never overwrites a restored data root).
test:
	verify/golden/testdata.sh
	$(MAKE) -C hellstone test
	$(MAKE) -C verify test
	verify/golden/run.sh
	verify/golden/progression.sh

# Replay the committed oracle runs (verify/golden) with the native tick.
golden:
	verify/golden/run.sh

assets:
	$(MAKE) -C cs assets TERRARIA_CONTENT="$(TERRARIA_CONTENT)"

clean:
	$(MAKE) -C hellstone clean
