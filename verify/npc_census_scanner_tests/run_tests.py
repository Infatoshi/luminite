#!/usr/bin/env python3
from __future__ import annotations

import hashlib
import json
import os
import re
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from typing import Any, Iterable


RUNNER_PATH = Path(os.path.abspath(__file__))
TEST_ROOT = RUNNER_PATH.parent
VERIFY_ROOT = TEST_ROOT.parent
REPO_ROOT = VERIFY_ROOT.parent
POLICY_PATH = VERIFY_ROOT / "npc_census_policy.json"
SCANNER_PATH = VERIFY_ROOT / "npc_census_scan.py"
ROSLYN_PROJECT = VERIFY_ROOT / "NpcCensusScanner" / "NpcCensusScanner.csproj"
ROSLYN_PROGRAM = VERIFY_ROOT / "NpcCensusScanner" / "Program.cs"
CASES_PATH = TEST_ROOT / "cases.json"
MUTATIONS_PATH = TEST_ROOT / "mutations.json"
FIXTURE_ROOT = TEST_ROOT / "fixtures"
PRODUCTION_SCANNER_PATHS = (SCANNER_PATH, ROSLYN_PROJECT, ROSLYN_PROGRAM)


class PathSafetyError(AssertionError):
	pass


def checked_path(
	path: Path,
	*,
	expected: str | None = None,
	allow_missing_suffix: bool = False,
) -> Path:
	raw = Path(path)
	if ".." in raw.parts:
		raise PathSafetyError(f"parent traversal is not allowed: {raw}")
	absolute = Path(os.path.abspath(os.fspath(raw)))
	parts = absolute.parts
	if not parts or absolute.anchor != os.path.sep:
		raise PathSafetyError(f"path is not absolute: {absolute}")
	current = Path(parts[0])
	for index, part in enumerate(parts[1:], 1):
		current /= part
		try:
			status = os.lstat(current)
		except FileNotFoundError:
			if allow_missing_suffix:
				return absolute
			raise PathSafetyError(f"path component is missing: {current}")
		if stat.S_ISLNK(status.st_mode):
			raise PathSafetyError(f"symlink path component is not allowed: {current}")
		if index < len(parts) - 1 and not stat.S_ISDIR(status.st_mode):
			raise PathSafetyError(f"non-directory path ancestor: {current}")
	if expected is not None:
		status = os.lstat(absolute)
		if expected == "file" and not stat.S_ISREG(status.st_mode):
			raise PathSafetyError(f"path is not a regular file: {absolute}")
		if expected == "directory" and not stat.S_ISDIR(status.st_mode):
			raise PathSafetyError(f"path is not a directory: {absolute}")
	return absolute


def safe_read_text(path: Path) -> str:
	return checked_path(path, expected="file").read_text(encoding="utf-8")


def load_json(path: Path) -> Any:
	checked = checked_path(path, expected="file")

	def no_duplicates(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
		result = dict(pairs)
		if len(result) != len(pairs):
			raise AssertionError(f"duplicate JSON key in {checked}")
		return result

	return json.loads(checked.read_text(encoding="utf-8"), object_pairs_hook=no_duplicates)


def canonical_bytes(value: Any) -> bytes:
	return (json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":")) + "\n").encode()


def section_digest(value: Any) -> str:
	return hashlib.sha256(canonical_bytes(value)).hexdigest()


def scanner_is_complete(paths: Iterable[Path] = PRODUCTION_SCANNER_PATHS) -> bool:
	complete = True
	for path in paths:
		checked = checked_path(path, allow_missing_suffix=True)
		try:
			status = os.lstat(checked)
		except FileNotFoundError:
			complete = False
			continue
		if stat.S_ISLNK(status.st_mode):
			raise PathSafetyError(f"scanner path is a symlink: {checked}")
		if not stat.S_ISREG(status.st_mode):
			raise PathSafetyError(f"scanner path is not a regular file: {checked}")
	return complete


def relative_test_path(value: str, test_root: Path = TEST_ROOT) -> Path:
	checked_root = checked_path(test_root, expected="directory")
	raw = Path(value)
	if raw.is_absolute() or ".." in raw.parts:
		raise PathSafetyError(f"unsafe fixture path: {value}")
	path = Path(os.path.abspath(checked_root / raw))
	try:
		path.relative_to(checked_root)
	except ValueError as error:
		raise PathSafetyError(f"fixture escapes test root: {value}") from error
	return checked_path(path, expected="file")


def discover_fixture_paths(
	catalog: dict[str, Any],
	*,
	test_root: Path = TEST_ROOT,
	fixture_root: Path = FIXTURE_ROOT,
) -> dict[str, Path]:
	checked_root = checked_path(test_root, expected="directory")
	directory = checked_path(fixture_root, expected="directory")
	declared: dict[str, Path] = {}
	for case in catalog["cases"]:
		path = relative_test_path(case["source"], checked_root)
		if path.parent != directory:
			raise PathSafetyError(f"fixture must be a direct child of {directory}: {path}")
		if case["name"] in declared:
			raise AssertionError(f"duplicate fixture case: {case['name']}")
		declared[case["name"]] = path
	actual: set[Path] = set()
	for entry in directory.iterdir():
		if entry.suffix != ".cs":
			continue
		actual.add(checked_path(entry, expected="file"))
	if set(declared.values()) != actual:
		raise AssertionError(
			f"fixture catalog differs: declared={sorted(map(str, declared.values()))} actual={sorted(map(str, actual))}"
		)
	return declared


def checked_output_path(output: Path) -> Path:
	checked_path(output.parent, expected="directory")
	checked = checked_path(output, allow_missing_suffix=True)
	try:
		status = os.lstat(checked)
	except FileNotFoundError:
		return checked
	if stat.S_ISLNK(status.st_mode):
		raise PathSafetyError(f"output path is a symlink: {checked}")
	if not stat.S_ISREG(status.st_mode):
		raise PathSafetyError(f"output path is not a regular file: {checked}")
	return checked


def assert_static_path_safety() -> None:
	for path, expected in (
		(RUNNER_PATH, "file"),
		(TEST_ROOT, "directory"),
		(VERIFY_ROOT, "directory"),
		(REPO_ROOT, "directory"),
		(POLICY_PATH, "file"),
		(CASES_PATH, "file"),
		(MUTATIONS_PATH, "file"),
		(FIXTURE_ROOT, "directory"),
	):
		checked_path(path, expected=expected)
	scanner_is_complete()
	catalog = load_json(CASES_PATH)
	discover_fixture_paths(catalog)


def run_fixture(case: dict[str, Any], source: Path, output: Path) -> dict[str, Any]:
	assert_static_path_safety()
	checked_source = checked_path(source, expected="file")
	checked_policy = checked_path(POLICY_PATH, expected="file")
	checked_output = checked_output_path(output)
	if not scanner_is_complete():
		raise AssertionError(
			"production scanner is absent; required files: "
			+ ", ".join(str(path.relative_to(REPO_ROOT)) for path in PRODUCTION_SCANNER_PATHS)
		)
	command = [
		sys.executable,
		"-B",
		str(checked_path(SCANNER_PATH, expected="file")),
		"fixture",
		"--policy",
		str(checked_policy),
		"--case",
		case["name"],
		"--source",
		str(checked_source),
		"--output",
		str(checked_output),
	]
	completed = subprocess.run(
		command,
		cwd=checked_path(REPO_ROOT, expected="directory"),
		check=False,
		capture_output=True,
		text=True,
	)
	if completed.returncode != 0:
		raise AssertionError(
			f"scanner failed for {case['name']} with {completed.returncode}\n"
			f"stdout:\n{completed.stdout}\nstderr:\n{completed.stderr}"
		)
	checked_output = checked_path(checked_output, expected="file")
	raw = checked_output.read_bytes()
	result = load_json(checked_output)
	if raw != canonical_bytes(result):
		raise AssertionError(f"scanner output is not canonical JSON: {checked_output}")
	return result


TYPE_ALIASES = {
	"bool": "System.Boolean",
	"Color": "Microsoft.Xna.Framework.Color",
	"float": "System.Single",
	"IEntitySource": "Terraria.DataStructures.IEntitySource",
	"int": "System.Int32",
	"NPCSpawnParams": "Terraria.NPCSpawnParams",
	"Stopwatch": "System.Diagnostics.Stopwatch",
	"Vector2": "Microsoft.Xna.Framework.Vector2",
}


def matching_parenthesis(text: str, opening: int) -> int:
	depth = 0
	state = "code"
	index = opening
	while index < len(text):
		character = text[index]
		next_character = text[index + 1] if index + 1 < len(text) else ""
		if state == "line":
			if character == "\n":
				state = "code"
		elif state == "block":
			if character == "*" and next_character == "/":
				state = "code"
				index += 1
		elif state == "string":
			if character == "\\":
				index += 1
			elif character == '"':
				state = "code"
		elif state == "verbatim":
			if character == '"' and next_character == '"':
				index += 1
			elif character == '"':
				state = "code"
		elif state == "character":
			if character == "\\":
				index += 1
			elif character == "'":
				state = "code"
		else:
			if character == "/" and next_character == "/":
				state = "line"
				index += 1
			elif character == "/" and next_character == "*":
				state = "block"
				index += 1
			elif character == "@" and next_character == '"':
				state = "verbatim"
				index += 1
			elif character == '"':
				state = "string"
			elif character == "'":
				state = "character"
			elif character == "(":
				depth += 1
			elif character == ")":
				depth -= 1
				if depth == 0:
					return index
		index += 1
	raise AssertionError("unclosed method parameter list")


def split_parameters(text: str) -> list[str]:
	result: list[str] = []
	start = 0
	depth = 0
	for index, character in enumerate(text):
		if character in "<([{":
			depth += 1
		elif character in ">)]}":
			depth -= 1
		elif character == "," and depth == 0:
			result.append(text[start:index].strip())
			start = index + 1
	last = text[start:].strip()
	if last:
		result.append(last)
	return result


def strip_default(parameter: str) -> str:
	depth = 0
	for index, character in enumerate(parameter):
		if character in "<([{":
			depth += 1
		elif character in ">)]}":
			depth -= 1
		elif character == "=" and depth == 0:
			return parameter[:index].strip()
	return parameter.strip()


def normalized_parameter_type(parameter: str) -> str:
	declaration = strip_default(parameter)
	tokens = declaration.split()
	while tokens and tokens[0] in {"this", "ref", "out", "in", "params", "scoped"}:
		tokens.pop(0)
	if len(tokens) < 2:
		raise AssertionError(f"cannot parse parameter declaration: {parameter}")
	type_text = "".join(tokens[:-1]).replace("global::", "")
	return TYPE_ALIASES.get(type_text, type_text)


def declared_method_parameter_types(source: str, method_name: str) -> list[list[str]]:
	declaration = re.compile(
		r"(?m)^[ \t]*(?:(?:public|private|protected|internal|static|virtual|override|sealed|async|unsafe|partial|extern|new)\s+)+"
		r"[A-Za-z_][A-Za-z0-9_.<>,?\[\]]*\s+" + re.escape(method_name) + r"\s*\("
	)
	result: list[list[str]] = []
	for match in declaration.finditer(source):
		opening = source.find("(", match.start(), match.end())
		closing = matching_parenthesis(source, opening)
		parameters = split_parameters(source[opening + 1 : closing])
		result.append([normalized_parameter_type(parameter) for parameter in parameters])
	return result


class PathSafetyTests(unittest.TestCase):
	def test_all_static_scanner_and_test_paths_have_safe_ancestry(self) -> None:
		assert_static_path_safety()

	def test_load_json_rejects_symlink_leaf_and_ancestor(self) -> None:
		with tempfile.TemporaryDirectory(prefix="path-json-", dir=TEST_ROOT) as temp_text:
			temp = checked_path(Path(temp_text), expected="directory")
			real = temp / "real"
			real.mkdir()
			value = real / "value.json"
			value.write_text('{"ok":true}\n', encoding="utf-8")
			leaf = temp / "leaf.json"
			leaf.symlink_to(value)
			ancestor = temp / "ancestor"
			ancestor.symlink_to(real, target_is_directory=True)
			with self.assertRaises(PathSafetyError):
				load_json(leaf)
			with self.assertRaises(PathSafetyError):
				load_json(ancestor / "value.json")

	def test_load_json_rejects_duplicate_keys(self) -> None:
		with tempfile.TemporaryDirectory(prefix="path-duplicate-", dir=TEST_ROOT) as temp_text:
			temp = checked_path(Path(temp_text), expected="directory")
			duplicate = temp / "duplicate.json"
			duplicate.write_text('{"same":1,"same":2}\n', encoding="utf-8")
			with self.assertRaisesRegex(AssertionError, "duplicate JSON key"):
				load_json(duplicate)

	def test_scanner_completeness_rejects_symlink_leaf_and_ancestor(self) -> None:
		with tempfile.TemporaryDirectory(prefix="path-scanner-", dir=TEST_ROOT) as temp_text:
			temp = checked_path(Path(temp_text), expected="directory")
			real = temp / "real"
			real.mkdir()
			paths = []
			for name in ("wrapper.py", "scanner.csproj", "Program.cs"):
				path = real / name
				path.write_text("safe\n", encoding="utf-8")
				paths.append(path)
			self.assertTrue(scanner_is_complete(paths))
			linked_leaf = temp / "linked-wrapper.py"
			linked_leaf.symlink_to(paths[0])
			with self.assertRaises(PathSafetyError):
				scanner_is_complete([linked_leaf, paths[1], paths[2]])
			linked = temp / "linked"
			linked.symlink_to(real, target_is_directory=True)
			with self.assertRaises(PathSafetyError):
				scanner_is_complete([linked / path.name for path in paths])

	def test_fixture_discovery_rejects_symlink_leaf_and_ancestor(self) -> None:
		with tempfile.TemporaryDirectory(prefix="path-fixture-", dir=TEST_ROOT) as temp_text:
			temp = checked_path(Path(temp_text), expected="directory")
			real = temp / "real"
			real.mkdir()
			source = real / "case.cs"
			source.write_text("class Case {}\n", encoding="utf-8")
			fixture_root = temp / "fixtures"
			fixture_root.mkdir()
			linked_source = fixture_root / "case.cs"
			linked_source.symlink_to(source)
			catalog = {"cases": [{"name": "case", "source": "fixtures/case.cs"}]}
			with self.assertRaises(PathSafetyError):
				discover_fixture_paths(catalog, test_root=temp, fixture_root=fixture_root)
			linked_root = temp / "linked-fixtures"
			linked_root.symlink_to(real, target_is_directory=True)
			with self.assertRaises(PathSafetyError):
				discover_fixture_paths(catalog, test_root=temp, fixture_root=linked_root)

	def test_output_rejects_symlink_leaf_and_ancestor(self) -> None:
		with tempfile.TemporaryDirectory(prefix="path-output-", dir=TEST_ROOT) as temp_text:
			temp = checked_path(Path(temp_text), expected="directory")
			real = temp / "real"
			real.mkdir()
			value = real / "value.json"
			value.write_text("{}\n", encoding="utf-8")
			leaf = temp / "leaf.json"
			leaf.symlink_to(value)
			ancestor = temp / "ancestor"
			ancestor.symlink_to(real, target_is_directory=True)
			with self.assertRaises(PathSafetyError):
				checked_output_path(leaf)
			with self.assertRaises(PathSafetyError):
				checked_output_path(ancestor / "new.json")


class PolicyTests(unittest.TestCase):
	def test_policy_is_reviewed(self) -> None:
		policy = load_json(POLICY_PATH)
		self.assertEqual(policy["schema_version"], 2)
		self.assertEqual(policy["policy_status"], "reviewed")
		self.assertEqual(policy["unresolved_allowlists"], {"base": [], "tml": []})

	def test_source_policy_is_exact_and_disjoint(self) -> None:
		policy = load_json(POLICY_PATH)
		base = policy["scope"]["base"]["source_paths"]
		tml = policy["scope"]["tml"]["source_paths"]
		patches = policy["scope"]["patches"]["source_paths"]
		self.assertEqual((len(base), len(tml), len(patches)), (14, 21, 6))
		self.assertEqual(base, sorted(base))
		self.assertEqual(tml, sorted(tml))
		self.assertEqual(patches, sorted(patches))
		self.assertEqual(len(set(base + tml + patches)), 41)
		for path in base + tml + patches:
			self.assertFalse(Path(path).is_absolute())
			self.assertNotIn("..", Path(path).parts)
			checked_path(REPO_ROOT / path, expected="file")

	def test_root_selectors_resolve_declared_signatures(self) -> None:
		policy = load_json(POLICY_PATH)
		roots = policy["root_methods"]
		self.assertEqual(len(roots), 34)
		self.assertEqual(len({root["root_id"] for root in roots}), len(roots))
		for project_id in ("base", "tml"):
			project_policy = policy["scope"][project_id]
			project_path = checked_path(REPO_ROOT / project_policy["project_path"], expected="file")
			project_roots = [root for root in roots if root["project_id"] == project_id]
			self.assertEqual(len(project_roots), 17)
			sources = set(project_policy["source_paths"])
			for root in project_roots:
				self.assertEqual(
					set(root),
					{"method", "parameter_types", "project_id", "root_id", "source_path", "type"},
				)
				self.assertIn(root["source_path"], sources)
				source_path = checked_path(REPO_ROOT / root["source_path"], expected="file")
				self.assertEqual(source_path.parent, project_path.parent)
				source = source_path.read_text(encoding="utf-8")
				type_name = root["type"].rsplit(".", 1)[-1]
				self.assertRegex(source, rf"\b(?:class|struct)\s+{re.escape(type_name)}\b")
				matches = declared_method_parameter_types(source, root["method"])
				self.assertEqual(
					matches.count(root["parameter_types"]),
					1,
					f"unresolved root {root['root_id']}: expected={root['parameter_types']} declarations={matches}",
				)


class FixtureTests(unittest.TestCase):
	def test_fixture_catalog_is_closed(self) -> None:
		catalog = load_json(CASES_PATH)
		cases = catalog["cases"]
		self.assertEqual(len(cases), 6)
		self.assertEqual(len({case["name"] for case in cases}), len(cases))
		discovered = discover_fixture_paths(catalog)
		self.assertEqual(set(discovered), {case["name"] for case in cases})
		for case in cases:
			self.assertTrue(case["required_sections"])
			self.assertTrue(case["expected_tokens"])
			self.assertTrue(case["minimum_counts"])

	def test_mutation_catalog_is_closed(self) -> None:
		catalog = load_json(CASES_PATH)
		cases = {case["name"]: case for case in catalog["cases"]}
		fixtures = discover_fixture_paths(catalog)
		mutations = load_json(MUTATIONS_PATH)["mutations"]
		self.assertEqual(len(mutations), 12)
		self.assertEqual(len({item["name"] for item in mutations}), len(mutations))
		changed_sections = {section for item in mutations for section in item["changed_sections"]}
		self.assertIn("property_access", changed_sections)
		self.assertIn("rng_streams", changed_sections)
		for item in mutations:
			self.assertIn(item["case"], cases)
			self.assertTrue(item["changed_sections"])
			source = safe_read_text(fixtures[item["case"]])
			self.assertEqual(source.count(item["find"]), 1, item["name"])
			self.assertNotEqual(item["find"], item["replace"])


class ScannerAcceptanceTests(unittest.TestCase):
	@classmethod
	def setUpClass(cls) -> None:
		cls.catalog = load_json(CASES_PATH)
		cls.cases = {case["name"]: case for case in cls.catalog["cases"]}
		cls.fixtures = discover_fixture_paths(cls.catalog)

	def test_production_scanner_files_exist(self) -> None:
		missing = []
		for path in PRODUCTION_SCANNER_PATHS:
			checked = checked_path(path, allow_missing_suffix=True)
			try:
				status = os.lstat(checked)
			except FileNotFoundError:
				missing.append(path.relative_to(REPO_ROOT).as_posix())
				continue
			if stat.S_ISLNK(status.st_mode) or not stat.S_ISREG(status.st_mode):
				raise PathSafetyError(f"unsafe production scanner path: {checked}")
		self.assertEqual(missing, [], "production scanner is absent: " + ", ".join(missing))

	def test_scanner_output_contract_and_determinism(self) -> None:
		contract = self.catalog["fixture_output_contract"]
		with tempfile.TemporaryDirectory(prefix="npc-census-scanner-", dir=TEST_ROOT) as temp_text:
			temp = checked_path(Path(temp_text), expected="directory")
			for case in self.catalog["cases"]:
				source = self.fixtures[case["name"]]
				first_path = temp / f"{case['name']}-a.json"
				second_path = temp / f"{case['name']}-b.json"
				first = run_fixture(case, source, first_path)
				second = run_fixture(case, source, second_path)
				self.assertEqual(first_path.read_bytes(), second_path.read_bytes(), case["name"])
				self.assertEqual(first, second)
				self.assertEqual(first["schema_version"], contract["schema_version"])
				self.assertEqual(first["mode"], "fixture")
				self.assertEqual(first["case"], case["name"])
				for key in contract["required_top_level_keys"] + case["required_sections"]:
					self.assertIn(key, first, f"{case['name']} lacks {key}")
				for section, count in case["minimum_counts"].items():
					self.assertGreaterEqual(len(first[section]), count, f"{case['name']} {section}")
				packed = canonical_bytes(first).decode("utf-8")
				for token in case["expected_tokens"]:
					self.assertIn(token, packed, f"{case['name']} lacks token {token}")

	def test_mutations_change_required_semantic_sections(self) -> None:
		mutations = load_json(MUTATIONS_PATH)["mutations"]
		with tempfile.TemporaryDirectory(prefix="npc-census-mutations-", dir=TEST_ROOT) as temp_text:
			temp = checked_path(Path(temp_text), expected="directory")
			baseline: dict[str, dict[str, Any]] = {}
			for name, case in self.cases.items():
				baseline[name] = run_fixture(case, self.fixtures[name], temp / f"{name}-base.json")
			for index, item in enumerate(mutations):
				case = self.cases[item["case"]]
				source = safe_read_text(self.fixtures[item["case"]])
				self.assertEqual(source.count(item["find"]), 1, item["name"])
				mutated_source = checked_output_path(temp / f"{index:02d}-{item['name']}.cs")
				mutated_source.write_text(source.replace(item["find"], item["replace"]), encoding="utf-8", newline="\n")
				checked_path(mutated_source, expected="file")
				mutated = run_fixture(case, mutated_source, temp / f"{index:02d}-{item['name']}.json")
				self.assertNotEqual(
					baseline[item["case"]]["sources"],
					mutated["sources"],
					item["name"],
				)
				for section in item["changed_sections"]:
					self.assertNotEqual(
						section_digest(baseline[item["case"]][section]),
						section_digest(mutated[section]),
						f"{item['name']} did not change {section}",
					)


if __name__ == "__main__":
	assert_static_path_safety()
	unittest.main(verbosity=2)
