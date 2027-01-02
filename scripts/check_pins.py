#!/usr/bin/env python3
"""Check that Plan Paint's pins are well formed and agree with one another.

Plan Paint pins GUI.Forms once, by a minimum version (devkit.toml: major,
minimum, minimum_revision), and its harness once (harness.lock: the GUI.Forms
devkit, gui_forms_devkit). CI resolves devkit.toml to one green GUI.Forms build
(.ci/gui_forms-resolved.json, the devkit harness's resolve_gui_forms.py) and
links its prebuilt SDK; the browser build compiles that same commit's source.
Nothing else may name a GUI.Forms commit, and nothing checks that by itself:

- devkit.toml has the fields the resolver reads, in their forms, and its
  platforms include linux-x64 whenever they include macos-arm64 (the macOS
  build on the Linux build host runs the linux-x64 SDK's build-time tools);
- harness.lock names gui_forms_devkit and one full commit;
- no source pin of GUI.Forms is left beside devkit.toml
  (third_party/gui-forms.lock.json, gui_forms.lock);
- a workflow that checks GUI.Forms out takes the ref from an expression (the
  resolved revision), never a literal commit, branch or tag;
- a workflow that calls one of template_harness's reusable workflows names a
  full commit after the @, the same one in every call, and a workflow that uses
  gui_forms_devkit's names harness.lock's commit (GitHub reads no lock file
  there);
- EMSDK_PYTHON, wherever a workflow sets it, is a full path: Emscripten makes
  a bare name absolute against each emcc's working directory, and the nested
  emcc that fills an empty cache then finds no Python (GUI.Forms 0c880f45c).

With --resolved FILE (resolve_gui_forms.py's record) it also checks that the
record is of devkit.toml's repository, major and floors. With --gui-forms DIR
as well (the browser build's source checkout, scripts/fetch-gui-forms.py) it
checks that the checkout is the resolved commit and that template_harness/
beside it is the commit GUI.Forms' own harness.lock pins. Exits 1 and lists
every problem.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tomllib
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
COMMIT = re.compile(r"[0-9a-f]{40}")
VERSION = re.compile(r"(\d+)\.(\d+)\.(\d+)")
REPOSITORY = re.compile(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+")
DEVKIT_REPOSITORY = "malkuth-software/gui_forms_devkit"
PLATFORMS = ("linux-x64", "linux-arm64", "macos-arm64", "windows-x64", "windows-arm64")
CHANNELS = ("main", "stable")
SOURCE_PINS = ("third_party/gui-forms.lock.json", "gui_forms.lock")
LOCK_LINE = re.compile(r'^commit\s*=\s*"([^"]*)"\s*$', re.MULTILINE)
LOCK_REPOSITORY = re.compile(r'^repository\s*=\s*"([^"]*)"\s*$', re.MULTILINE)
HARNESS_USE = re.compile(r"^\s*(?:-\s*)?uses:\s*malkuth-software/template_harness/[^@\s]+@(\S+)", re.MULTILINE)
DEVKIT_USE = re.compile(r"^\s*(?:-\s*)?uses:\s*malkuth-software/gui_forms_devkit/[^@\s]+@(\S+)", re.MULTILINE)
GUI_FORMS_CHECKOUT = re.compile(r"^\s*repository:\s*['\"]?malkuth-software/gui_forms['\"]?\s*$")
REF = re.compile(r"^\s*ref:\s*(.*?)\s*$")
EMSDK_PYTHON = re.compile(r"^\s*EMSDK_PYTHON:\s*(.*?)\s*$", re.MULTILINE)


def lock_commit(text: str, name: str, problems: list[str]) -> str:
    """The one commit a TOML lock names, or "" with a problem."""
    found = LOCK_LINE.findall(text)
    if len(found) != 1:
        problems.append(name + ": needs exactly one commit line, has " + str(len(found)))
        return ""
    if COMMIT.fullmatch(found[0]) is None:
        problems.append(name + ": commit " + found[0] + " is not 40 lowercase hexadecimal characters")
        return ""
    return found[0]


def harness_lock(text: str, problems: list[str]) -> str:
    """harness.lock's devkit commit, or "" with a problem."""
    repositories = LOCK_REPOSITORY.findall(text)
    if repositories != [DEVKIT_REPOSITORY]:
        problems.append("harness.lock: names " + (", ".join(repositories) or "no repository") +
                        "; Plan Paint builds with " + DEVKIT_REPOSITORY)
    return lock_commit(text, "harness.lock", problems)


def version(text: object) -> tuple[int, int, int] | None:
    match = VERSION.fullmatch(text) if isinstance(text, str) else None
    return (int(match.group(1)), int(match.group(2)), int(match.group(3))) if match else None


def devkit_pin(text: str, problems: list[str]) -> dict[str, Any]:
    """devkit.toml's [gui_forms] table, checked; {} when it cannot be read."""
    try:
        pin = tomllib.loads(text).get("gui_forms")
    except tomllib.TOMLDecodeError as error:
        problems.append("devkit.toml: not TOML (" + str(error) + ")")
        return {}
    if not isinstance(pin, dict):
        problems.append("devkit.toml: no [gui_forms] table")
        return {}
    before = len(problems)
    if not isinstance(pin.get("repository"), str) or REPOSITORY.fullmatch(pin["repository"]) is None:
        problems.append("devkit.toml: repository is not owner/name")
    major = pin.get("major")
    if not isinstance(major, int) or isinstance(major, bool) or major < 0:
        problems.append("devkit.toml: major is not a whole number")
    minimum = version(pin.get("minimum"))
    if minimum is None:
        problems.append("devkit.toml: minimum is not major.minor.patch")
    elif isinstance(major, int) and minimum[0] != major:
        problems.append("devkit.toml: minimum " + str(pin["minimum"]) + " is outside major " + str(major))
    if "minimum_revision" in pin and (not isinstance(pin["minimum_revision"], str)
                                      or COMMIT.fullmatch(pin["minimum_revision"]) is None):
        problems.append("devkit.toml: minimum_revision is not 40 lowercase hexadecimal characters")
    if pin.get("channel", "main") not in CHANNELS:
        problems.append("devkit.toml: channel is not one of " + ", ".join(CHANNELS))
    platforms = pin.get("platforms")
    if not isinstance(platforms, list) or not platforms or any(p not in PLATFORMS for p in platforms):
        problems.append("devkit.toml: platforms is not a list of " + ", ".join(PLATFORMS))
    elif "macos-arm64" in platforms and "linux-x64" not in platforms:
        problems.append("devkit.toml: platforms has macos-arm64 without linux-x64, whose SDK gives the macOS "
                        "cross build its build-time tools")
    return pin if len(problems) == before else {}


def sibling_ref(lines: list[str], index: int) -> str:
    """The ref: beside the mapping key at lines[index] (the same `with:` block), or ""."""
    indent = len(lines[index]) - len(lines[index].lstrip())
    for step in (-1, 1):
        position = index + step
        while 0 <= position < len(lines):
            line = lines[position]
            position += step
            if not line.strip() or line.lstrip().startswith("#"):
                continue
            depth = len(line) - len(line.lstrip())
            if depth < indent:
                break
            found = REF.match(line) if depth == indent else None
            if found:
                return found.group(1).strip("'\"")
    return ""


def workflow_problems(name: str, text: str, devkit: str) -> list[str]:
    """What one workflow file pins wrongly."""
    problems: list[str] = []
    for used in HARNESS_USE.findall(text):
        if COMMIT.fullmatch(used) is None:
            problems.append(name + ": calls template_harness at " + used + ", not at a full commit")
    for used in DEVKIT_USE.findall(text):
        if used != devkit:
            problems.append(name + ": uses gui_forms_devkit at " + used + ", but harness.lock pins " + devkit)
    lines = text.splitlines()
    for index, line in enumerate(lines):
        if GUI_FORMS_CHECKOUT.match(line) is None:
            continue
        ref = sibling_ref(lines, index)
        if not ref.startswith("${{"):
            problems.append(name + ":" + str(index + 1) + ": checks GUI.Forms out at " + (ref or "its default branch") +
                            "; take the revision devkit.toml resolves to (.ci/gui_forms-resolved.json)")
    for value in EMSDK_PYTHON.findall(text):
        bare = value.strip("'\"")
        if not (bare.startswith("/") or bare.startswith("${{")):
            problems.append(name + ": EMSDK_PYTHON is " + value + "; give the interpreter's full path")
    return problems


def resolved_problems(record: dict[str, Any], pin: dict[str, Any]) -> list[str]:
    """The resolver's record against devkit.toml."""
    problems: list[str] = []
    revision = record.get("revision")
    if not isinstance(revision, str) or COMMIT.fullmatch(revision) is None:
        problems.append("resolved: revision is not a full commit")
    if record.get("repository") != pin.get("repository"):
        problems.append("resolved: of " + str(record.get("repository")) + ", but devkit.toml pins " +
                        str(pin.get("repository")))
    resolved_version = version(record.get("version"))
    minimum = version(pin.get("minimum"))
    if resolved_version is None:
        problems.append("resolved: version " + str(record.get("version")) + " is not major.minor.patch")
    elif minimum is not None and (resolved_version[0] != pin.get("major") or resolved_version < minimum):
        problems.append("resolved: version " + str(record["version"]) + " is outside devkit.toml's major " +
                        str(pin.get("major")) + " at or above " + str(pin.get("minimum")))
    if pin.get("minimum_revision") and record.get("minimum_revision") != pin["minimum_revision"]:
        problems.append("resolved: under the revision floor " + str(record.get("minimum_revision")) +
                        ", but devkit.toml's is " + pin["minimum_revision"] + "; resolve again")
    return problems


def head(path: Path) -> str:
    return subprocess.run(["git", "-C", str(path), "rev-parse", "HEAD"], capture_output=True, text=True,
                          check=False).stdout.strip()


def checkout_problems(gui_forms: Path, revision: str) -> list[str]:
    """The browser build's GUI.Forms checkout, and template_harness beside it, against the resolved revision."""
    problems: list[str] = []
    at = head(gui_forms)
    if at != revision:
        problems.append(str(gui_forms) + ": at " + (at or "no commit") + ", but devkit.toml resolves to " + revision)
    lock = gui_forms / "harness.lock"
    if not lock.is_file():
        problems.append(str(lock) + ": missing")
        return problems
    theirs = lock_commit(lock.read_text(encoding="utf-8"), str(lock), problems)
    harness = gui_forms.parent / "template_harness"
    at = head(harness)
    if theirs and at != theirs:
        problems.append(str(harness) + ": at " + (at or "no commit") + ", but GUI.Forms at " + revision +
                        " builds with template_harness " + theirs)
    return problems


def repository_problems(root: Path, resolved: Path | None = None, gui_forms: Path | None = None) -> list[str]:
    problems: list[str] = []
    devkit = harness_lock((root / "harness.lock").read_text(encoding="utf-8"), problems)
    pin_file = root / "devkit.toml"
    pin = devkit_pin(pin_file.read_text(encoding="utf-8"), problems) if pin_file.is_file() else {}
    if not pin_file.is_file():
        problems.append("devkit.toml: missing")
    for name in SOURCE_PINS:
        if (root / name).exists():
            problems.append(name + ": a source pin of GUI.Forms beside devkit.toml; remove it")
    template_harness: set[str] = set()
    for workflow in sorted((root / ".github").glob("**/*.yml")):
        text = workflow.read_text(encoding="utf-8")
        problems.extend(workflow_problems(workflow.relative_to(root).as_posix(), text, devkit))
        template_harness.update(HARNESS_USE.findall(text))
    if len(template_harness) > 1:
        problems.append("the workflows call template_harness at " + ", ".join(sorted(template_harness)) +
                        "; one commit for every call")
    if resolved is not None and pin:
        record = json.loads(resolved.read_text(encoding="utf-8"))
        problems.extend(resolved_problems(record, pin))
        if gui_forms is not None and isinstance(record.get("revision"), str):
            problems.extend(checkout_problems(gui_forms, record["revision"]))
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--resolved", type=Path, help="resolve_gui_forms.py's record (.ci/gui_forms-resolved.json)")
    parser.add_argument("--gui-forms", type=Path, help="the browser build's GUI.Forms checkout (needs --resolved)")
    args = parser.parse_args()
    if args.gui_forms is not None and args.resolved is None:
        parser.error("--gui-forms needs --resolved")
    problems = repository_problems(ROOT, args.resolved, args.gui_forms)
    for problem in problems:
        print(problem, file=sys.stderr)
    if not problems:
        print("pins agree")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
