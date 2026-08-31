#!/usr/bin/env python3
from __future__ import annotations

import hashlib
import json
import os
import stat
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any


VERIFY_ROOT = Path(os.path.abspath(__file__)).parent
REPO_ROOT = VERIFY_ROOT.parent
ROSLYN_PROJECT = VERIFY_ROOT / "NpcCensusScanner" / "NpcCensusScanner.csproj"


def canonical_bytes(value: Any) -> bytes:
	return (json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":")) + "\n").encode()


def usage() -> None:
	sys.stderr.write(
		"usage:\n"
		"  npc_census_scan.py production --project base|tml --policy PATH --dotnet PATH --output PATH\n"
		"  npc_census_scan.py fixture --policy PATH --case NAME --source PATH --output PATH\n"
	)


def require_file(path: Path) -> Path:
	raw = Path(path)
	absolute = Path(os.path.abspath(os.fspath(raw)))
	status = os.lstat(absolute)
	if stat.S_ISLNK(status.st_mode):
		raise SystemExit("symlink path is not allowed: " + str(absolute))
	if not stat.S_ISREG(status.st_mode):
		raise SystemExit("path is not a regular file: " + str(absolute))
	return absolute


def resolve_dotnet(value: str | None) -> tuple[Path, Path]:
	if value:
		raw = Path(os.path.abspath(value))
		if raw.is_file():
			return raw, raw.parent
		candidate = raw / "dotnet"
		if candidate.is_file():
			return candidate, raw
	env_root = os.environ.get("DOTNET_ROOT")
	if env_root:
		root = Path(os.path.abspath(env_root))
		exe = root / "dotnet"
		if exe.is_file():
			return exe, root
	fallback = Path("/home/infatoshi/dotnet/dotnet")
	if fallback.is_file():
		return fallback, fallback.parent
	raise SystemExit("dotnet executable was not found")


def artifacts_dir() -> Path:
	override = os.environ.get("NPC_CENSUS_ARTIFACTS")
	if override:
		path = Path(os.path.abspath(override))
		path.mkdir(parents=True, exist_ok=True)
		return path
	home = os.environ.get("DOTNET_CLI_HOME")
	if home:
		path = Path(os.path.abspath(home)) / "npc-census-scanner-artifacts"
		path.mkdir(parents=True, exist_ok=True)
		return path
	path = Path(tempfile.mkdtemp(prefix="npc-census-scanner-"))
	return path


def build_env(dotnet_root: Path) -> dict[str, str]:
	env = dict(os.environ)
	cli_home = artifacts_dir().parent / "dotnet-home"
	cli_home.mkdir(parents=True, exist_ok=True)
	nuget = artifacts_dir().parent / "nuget"
	nuget.mkdir(parents=True, exist_ok=True)
	env.update(
		{
			"DOTNET_ROOT": str(dotnet_root),
			"DOTNET_CLI_HOME": str(cli_home),
			"NUGET_PACKAGES": str(nuget),
			"DOTNET_CLI_TELEMETRY_OPTOUT": "1",
			"DOTNET_NOLOGO": "1",
			"DOTNET_SKIP_FIRST_TIME_EXPERIENCE": "1",
			"PYTHONDONTWRITEBYTECODE": "1",
		}
	)
	return env


def find_dll(artifacts: Path) -> Path:
	matches = []
	for path in artifacts.rglob("NpcCensusScanner.dll"):
		if path.name != "NpcCensusScanner.dll":
			continue
		runtime = path.with_name("NpcCensusScanner.runtimeconfig.json")
		if runtime.is_file():
			matches.append(path)
	if not matches:
		raise SystemExit("built NpcCensusScanner.dll was not found under " + str(artifacts))
	matches.sort(key=lambda item: str(item))
	return matches[0]


def ensure_built(dotnet_exe: Path, dotnet_root: Path) -> Path:
	artifacts = artifacts_dir()
	stamp = artifacts / "NpcCensusScanner.dll.stamp"
	program = require_file(VERIFY_ROOT / "NpcCensusScanner" / "Program.cs")
	project = require_file(ROSLYN_PROJECT)
	digest = hashlib.sha256(program.read_bytes() + project.read_bytes()).hexdigest()
	if stamp.is_file() and stamp.read_text(encoding="utf-8") == digest:
		try:
			return find_dll(artifacts)
		except SystemExit:
			pass
	command = [
		str(dotnet_exe),
		"build",
		str(project),
		"--artifacts-path",
		str(artifacts),
		"-p:RestoreIgnoreFailedSources=true",
		"-p:RestoreSources=",
		"--warnaserror",
	]
	completed = subprocess.run(command, cwd=str(REPO_ROOT), env=build_env(dotnet_root), capture_output=True, text=True)
	if completed.returncode != 0:
		raise SystemExit(
			"scanner build failed with "
			+ str(completed.returncode)
			+ "\nstdout:\n"
			+ completed.stdout
			+ "\nstderr:\n"
			+ completed.stderr
		)
	stamp.write_text(digest, encoding="utf-8")
	return find_dll(artifacts)


def parse_args(argv: list[str]) -> dict[str, str]:
	if not argv:
		usage()
		raise SystemExit(2)
	mode = argv[0]
	if mode not in {"production", "fixture"}:
		usage()
		raise SystemExit(2)
	values: dict[str, str] = {"mode": mode}
	index = 1
	while index < len(argv):
		flag = argv[index]
		if not flag.startswith("--") or index + 1 >= len(argv):
			usage()
			raise SystemExit(2)
		values[flag[2:]] = argv[index + 1]
		index += 2
	required = {"policy", "output"}
	if mode == "production":
		required.update({"project", "dotnet"})
	else:
		required.update({"case", "source"})
	missing = [name for name in sorted(required) if name not in values]
	if missing:
		raise SystemExit("missing arguments: " + ", ".join(missing))
	if mode == "production" and values["project"] not in {"base", "tml"}:
		raise SystemExit("project must be base or tml")
	return values


def run_scanner(values: dict[str, str]) -> dict[str, Any]:
	dotnet_exe, dotnet_root = resolve_dotnet(values.get("dotnet"))
	dll = ensure_built(dotnet_exe, dotnet_root)
	output = Path(os.path.abspath(values["output"]))
	output.parent.mkdir(parents=True, exist_ok=True)
	with tempfile.TemporaryDirectory(prefix="npc-census-raw-") as temp_text:
		raw_path = Path(temp_text) / "raw.json"
		command = [
			str(dotnet_exe),
			"exec",
			str(dll),
			values["mode"],
			"--policy",
			str(Path(os.path.abspath(values["policy"]))),
			"--dotnet",
			str(dotnet_exe),
			"--output",
			str(raw_path),
			"--repo",
			str(REPO_ROOT),
		]
		if values["mode"] == "production":
			command.extend(["--project", values["project"]])
		else:
			command.extend(
				[
					"--case",
					values["case"],
					"--source",
					str(Path(os.path.abspath(values["source"]))),
				]
			)
		completed = subprocess.run(command, cwd=str(REPO_ROOT), env=build_env(dotnet_root), capture_output=True, text=True)
		if completed.returncode != 0:
			raise SystemExit(
				"scanner failed with "
				+ str(completed.returncode)
				+ "\nstdout:\n"
				+ completed.stdout
				+ "\nstderr:\n"
				+ completed.stderr
			)
		payload = json.loads(raw_path.read_text(encoding="utf-8"))
	encoded = canonical_bytes(payload)
	output.write_bytes(encoded)
	return payload


def main() -> int:
	values = parse_args(sys.argv[1:])
	run_scanner(values)
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
