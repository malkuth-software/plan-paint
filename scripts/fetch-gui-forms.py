#!/usr/bin/env python3
"""Check GUI.Forms' source out at the commit devkit.toml resolves to: the browser build only.

    python3 scripts/fetch-gui-forms.py [--resolved .ci/gui_forms-resolved.json] [--destination gui_forms]

Every native build links the prebuilt SDK and compiles none of GUI.Forms. The
browser build is the one place GUI.Forms compiles: no web SDK is published,
so web.yml compiles GUI.Forms' source (its native build-time tools, then the
Emscripten build). That source is never pinned separately: it is the commit
the devkit harness's resolve_gui_forms.py resolve wrote to
.ci/gui_forms-resolved.json, the same GUI.Forms the native jobs link.

GUI.Forms' tools find template_harness beside their checkout
(tools/harness_link.py: <checkout>/../template_harness), at the commit
GUI.Forms' own harness.lock pins, so that is checked out at template_harness/
beside gui_forms/. An existing checkout is kept only when it is that commit
and clean.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
COMMIT = re.compile(r"^[0-9a-f]{40}$")
LOCK_REPOSITORY = re.compile(r'^repository\s*=\s*"([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+)"', re.MULTILINE)
LOCK_COMMIT = re.compile(r'^commit\s*=\s*"([0-9a-f]{40})"', re.MULTILINE)


def git(*arguments):
    return subprocess.check_output(["git", *arguments], text=True).strip()


def checkout(repository, commit, destination):
    """`destination` at `commit` of github.com/`repository`, shallow; an existing clean one at it is kept."""
    if destination.exists():
        revision = git("-C", str(destination), "rev-parse", "HEAD")
        changes = git("-C", str(destination), "status", "--porcelain", "--untracked-files=no")
        if revision != commit or changes:
            raise SystemExit(f"{destination} is not a clean checkout of {commit}; remove it or name another --destination")
        return
    subprocess.run(["git", "init", "-q", str(destination)], check=True)
    # The checkout may be created by Windows Git and then read by MSYS2 Git.
    subprocess.run(["git", "-C", str(destination), "config", "core.autocrlf", "false"], check=True)
    subprocess.run(["git", "-C", str(destination), "remote", "add", "origin",
                    "https://github.com/" + repository + ".git"], check=True)
    subprocess.run(["git", "-C", str(destination), "fetch", "-q", "--depth=1", "origin", commit], check=True)
    subprocess.run(["git", "-C", str(destination), "checkout", "-q", "--detach", commit], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--resolved", type=Path, default=ROOT / ".ci/gui_forms-resolved.json")
    parser.add_argument("--destination", type=Path, default=ROOT / "gui_forms")
    args = parser.parse_args()
    if not args.resolved.is_file():
        raise SystemExit(f"No {args.resolved}: run the devkit harness's resolve_gui_forms.py resolve first")
    record = json.loads(args.resolved.read_text(encoding="utf-8"))
    repository = record.get("repository", "")
    revision = record.get("revision", "")
    if not COMMIT.match(revision) or "/" not in repository:
        raise SystemExit(f"{args.resolved} names no repository and full revision")
    destination = args.destination.resolve()
    checkout(repository, revision, destination)
    lock = (destination / "harness.lock").read_text(encoding="utf-8")
    harness_repository = LOCK_REPOSITORY.search(lock)
    harness_commit = LOCK_COMMIT.search(lock)
    if not harness_repository or not harness_commit:
        raise SystemExit(f"GUI.Forms at {revision} has no readable harness.lock")
    harness = destination.parent / "template_harness"
    checkout(harness_repository.group(1), harness_commit.group(1), harness)
    print(f"{destination} at {revision}; {harness} at {harness_commit.group(1)}")


if __name__ == "__main__":
    main()
