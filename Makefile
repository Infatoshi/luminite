# Root command surface. Forwards to owners. See SPEC.md.
# Do not invent oracle/train here until those binaries exist.

.PHONY: all test assets clean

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
