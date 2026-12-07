#!/usr/bin/env python3
"""The pinned Windows codec build tools (scripts/windows_build_tools.json): Meson and NASM.

  key       prints key=<Actions cache key> and path=<directory> to $GITHUB_OUTPUT (or stdout)
  restore   downloads what the directory lacks, checks each file's size and sha256, unpacks
            NASM and puts its directory on PATH ($GITHUB_PATH), and installs Meson's checked
            wheel into this Python with no index and no dependencies

The directory is .toolchain/windows-build-tools-<digest>/ under the workspace, named by the
manifest's digest, so a pin change makes a new one; CI keeps it in an Actions cache under that
key, and restore checks a cached file before it uses it.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = Path(__file__).with_name("windows_build_tools.json")


def load():
    data = MANIFEST.read_bytes()
    return json.loads(data), hashlib.sha256(data).hexdigest()[:16]


def destination(digest):
    return ROOT / ".toolchain" / ("windows-build-tools-" + digest)


def file_sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def checked(path, tool):
    return path.is_file() and path.stat().st_size == tool["bytes"] and file_sha256(path) == tool["sha256"]


def fetch(directory, tool):
    """The tool's release file in directory, downloaded when missing; refused unless its size and
    sha256 are the pinned ones."""
    if len(tool["sha256"]) != 64 or tool["bytes"] <= 0:
        raise SystemExit("windows_build_tools: " + tool["name"] + " has no pinned sha256 and size")
    path = directory / tool["name"]
    if checked(path, tool):
        return path
    partial = path.with_name(path.name + ".partial")
    print("downloading " + tool["url"], flush=True)
    with urllib.request.urlopen(tool["url"], timeout=120) as response, partial.open("wb") as stream:
        while block := response.read(1 << 20):
            stream.write(block)
    if not checked(partial, tool):
        partial.unlink()
        raise SystemExit("windows_build_tools: " + tool["name"] + " differs from its pinned size or sha256")
    partial.replace(path)
    return path


def emit(name, value):
    output = os.environ.get("GITHUB_OUTPUT")
    if output:
        with open(output, "a", encoding="utf-8") as stream:
            stream.write(name + "=" + value + "\n")
    else:
        print(name + "=" + value)


def restore(spec, digest):
    directory = destination(digest)
    directory.mkdir(parents=True, exist_ok=True)
    nasm = spec["tools"]["nasm"]
    archive = fetch(directory, nasm)
    unpacked = directory / "nasm"
    program = unpacked / nasm["program_directory"] / "nasm.exe"
    if not program.is_file():
        with zipfile.ZipFile(archive) as bundle:
            for member in bundle.namelist():
                if member.startswith(("/", "\\")) or ".." in Path(member).parts:
                    raise SystemExit("windows_build_tools: unsafe member " + member + " in " + nasm["name"])
            bundle.extractall(unpacked)
    if not program.is_file():
        raise SystemExit("windows_build_tools: " + nasm["name"] + " has no " + nasm["program_directory"] + "/nasm.exe")
    path_file = os.environ.get("GITHUB_PATH")
    if path_file:
        with open(path_file, "a", encoding="utf-8") as stream:
            stream.write(str(program.parent) + "\n")
    wheel = fetch(directory, spec["tools"]["meson"])
    subprocess.run([sys.executable, "-m", "pip", "install", "--disable-pip-version-check", "--no-index",
                    "--no-deps", str(wheel)], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("key", "restore"))
    arguments = parser.parse_args()
    spec, digest = load()
    if arguments.command == "key":
        emit("key", "plan-paint-windows-build-tools-" + digest)
        emit("path", destination(digest).relative_to(ROOT).as_posix())
    else:
        restore(spec, digest)


if __name__ == "__main__":
    main()
