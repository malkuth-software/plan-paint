#!/usr/bin/env python3
"""Check that Plan Paint's pins agree with one another.

Plan Paint writes each pin once: GUI.Forms in third_party/gui-forms.lock.json,
template_harness in harness.lock. Other places must repeat them exactly, and
nothing checks that by itself:

- a workflow that calls one of template_harness's reusable workflows names
  the harness commit after the @ (GitHub reads no lock file there);
- GUI.Forms' own tools, run from its checkout at gui_forms/, find the harness
  beside it at template_harness/ (GUI.Forms tools/harness_link.py), which is
  the one Plan Paint's harness.lock pins, so the two harness.lock files must
  name the same commit;
- EMSDK_PYTHON, wherever a workflow sets it, is a full path: Emscripten makes
  a bare name absolute against each emcc's working directory, and the nested
  emcc that fills an empty cache then finds no Python (GUI.Forms 0c880f45c).

With --gui-forms DIR (the fetched GUI.Forms checkout) it also checks that
checkout's commit and its harness.lock. Exits 1 and lists every disagreement.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
COMMIT = re.compile(r"[0-9a-f]{40}")
LOCK_LINE = re.compile(r'^commit\s*=\s*"([^"]*)"\s*$', re.MULTILINE)
HARNESS_USE = re.compile(r"^\s*(?:-\s*)?uses:\s*malkuth-software/template_harness/[^@\s]+@(\S+)", re.MULTILINE)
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


def gui_forms_commit(text: str, problems: list[str]) -> str:
    """The GUI.Forms commit third_party/gui-forms.lock.json pins."""
    try:
        lock = json.loads(text)
    except json.JSONDecodeError as error:
        problems.append("third_party/gui-forms.lock.json: not JSON (" + str(error) + ")")
        return ""
    commit = lock.get("commit", "") if isinstance(lock, dict) else ""
    if not isinstance(commit, str) or COMMIT.fullmatch(commit) is None:
        problems.append("third_party/gui-forms.lock.json: commit is not 40 lowercase hexadecimal characters")
        return ""
    return commit


def workflow_problems(name: str, text: str, harness: str) -> list[str]:
    """What one workflow file repeats wrongly."""
    problems: list[str] = []
    for used in HARNESS_USE.findall(text):
        if used != harness:
            problems.append(name + ": calls template_harness at " + used + ", but harness.lock pins " + harness)
    for value in EMSDK_PYTHON.findall(text):
        bare = value.strip("'\"")
        if not (bare.startswith("/") or bare.startswith("${{")):
            problems.append(name + ": EMSDK_PYTHON is " + value + "; give the interpreter's full path")
    return problems


def checkout_problems(gui_forms: Path, pinned: str, harness: str) -> list[str]:
    """The fetched GUI.Forms checkout against the two pins."""
    problems: list[str] = []
    head = subprocess.run(["git", "-C", str(gui_forms), "rev-parse", "HEAD"], capture_output=True, text=True,
                          check=False).stdout.strip()
    if head != pinned:
        problems.append(str(gui_forms) + ": at " + (head or "no commit") + ", but the lock pins " + pinned)
    lock = gui_forms / "harness.lock"
    if not lock.is_file():
        problems.append(str(lock) + ": missing")
        return problems
    theirs = lock_commit(lock.read_text(encoding="utf-8"), str(lock), problems)
    if theirs and theirs != harness:
        problems.append("harness.lock pins template_harness " + harness + ", but GUI.Forms at " + pinned +
                        " builds with " + theirs + "; move harness.lock to it")
    return problems


def repository_problems(root: Path, gui_forms: Path | None = None) -> list[str]:
    problems: list[str] = []
    harness = lock_commit((root / "harness.lock").read_text(encoding="utf-8"), "harness.lock", problems)
    pinned = gui_forms_commit((root / "third_party/gui-forms.lock.json").read_text(encoding="utf-8"), problems)
    if harness:
        for workflow in sorted((root / ".github/workflows").glob("*.yml")):
            problems.extend(workflow_problems(workflow.relative_to(root).as_posix(),
                                              workflow.read_text(encoding="utf-8"), harness))
    if gui_forms is not None and harness and pinned:
        problems.extend(checkout_problems(gui_forms, pinned, harness))
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--gui-forms", type=Path, help="the fetched GUI.Forms checkout, checked too")
    args = parser.parse_args()
    problems = repository_problems(ROOT, args.gui_forms)
    for problem in problems:
        print(problem, file=sys.stderr)
    if not problems:
        print("pins agree")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
