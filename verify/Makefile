# verify: cross-stack harness. Parity suite is UV-managed Python during
# migration; native replacements land per SPEC.md change rule.

.PHONY: test clean

test:
	cd parity && uv run pytest -q

clean:
	rm -rf parity/.pytest_cache parity/tests/__pycache__ parity/compare/__pycache__
