# cs: oracle workspace. Bootstrap tooling only; the oracle itself is dotnet,
# not Make. Decompiled trees are gitignored (see SPEC.md (appendix "Bootstrap the oracle")).

DOTNET ?= $(shell if command -v dotnet >/dev/null 2>&1; then \
	command -v dotnet; \
	elif [ -x "$$HOME/dotnet/dotnet" ]; then \
		printf '%s\n' "$$HOME/dotnet/dotnet"; \
	elif [ -x "$$HOME/.local/share/tModLoader/dotnet/dotnet" ]; then \
		printf '%s\n' "$$HOME/.local/share/tModLoader/dotnet/dotnet"; \
	fi)

.PHONY: bootstrap-oracle strip-oracle assets clean

# First-clone oracle bring-up: decompile Steam Terraria via tModLoader 1.4.4
# and build the vanilla baseline. Idempotent.
bootstrap-oracle:
	bash bootstrap.sh

# Offline autoplay variant: apply oracle/bootstrap/strip/ series (gitignored, from the
# private archive) and build. Then `bash oracle/bootstrap/play.sh` drops into a world per
# oracle/bootstrap/autoplay.yaml.
strip-oracle:
	bash bootstrap.sh --strip

assets:
	@if [ -z "$(strip $(TERRARIA_CONTENT))" ]; then \
		echo "assets: TERRARIA_CONTENT is required; use TERRARIA_CONTENT=/absolute/Content" >&2; \
		exit 2; \
	fi
	@if [ ! -d "$(TERRARIA_CONTENT)" ]; then \
		echo "assets: TERRARIA_CONTENT is not a directory: $(TERRARIA_CONTENT)" >&2; \
		exit 2; \
	fi
	@case "$(TERRARIA_CONTENT)" in /*) ;; *) \
		echo "assets: TERRARIA_CONTENT must be an absolute path: $(TERRARIA_CONTENT)" >&2; \
		exit 2; \
	esac
	@if [ -z "$(DOTNET)" ] || [ ! -x "$(DOTNET)" ]; then \
		echo "assets: .NET 8 SDK was not found" >&2; \
		exit 2; \
	fi
	"$(DOTNET)" run --project tools/XnbDump/XnbDump.csproj -- \
		--input "$(TERRARIA_CONTENT)" --output ../../out/cs/assets

clean:
	@true   # decompiled trees are disposable; remove oracle/decompiled by hand if needed
