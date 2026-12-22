#!/usr/bin/env python3
"""Restore the GUI.Forms SDK published for the pinned commit, so CI links it instead of compiling GUI.Forms.

    python3 scripts/restore-gui-forms-sdk.py restore <platform> [--archive FILE] [--github-env]
    python3 scripts/restore-gui-forms-sdk.py record <platform>...

GUI.Forms' CI publishes each platform's installed SDK from every tested main
build as gui-forms-sdk-<platform>.tar.gz in the pre-release build-<commit>
(native-platform.yml), the SDK gui_forms_devkit builds its programs on.
restore downloads the pinned commit's archive, checks it against the SHA-256
third_party/gui-forms.lock.json records under "sdks", and unpacks it at
.build/gui-forms-sdk/<platform>. With --github-env it names that prefix in
PAINT_GUI_FORMS_SDK for the later steps; scripts/native-build.sh then
configures against it (cmake/GUIFormsFrontend.cmake's find_package branch)
and packages from it, and no GUI.Forms source is compiled. A platform with
no recorded digest, or a pin with no published build, leaves the variable
unset and compiles the pinned source as before; a digest that does not
match is an error, never a silent fallback.

record writes the SHA-256 that GitHub reports for each named platform's
archive in build-<commit> into the lock (whoever moves the pin runs it, as
for the compiler cache digests under "caches").
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parents[1]
LOCK = ROOT / "third_party/gui-forms.lock.json"
PLATFORMS = ("windows-x64", "windows-arm64", "macos-arm64", "linux-x64", "linux-arm64")
TOP = "gui-forms-sdk"
CONFIG = Path("lib/cmake/GUIForms/GUIFormsConfig.cmake")


def asset_name(platform):
    return "gui-forms-sdk-" + platform + ".tar.gz"


def validated_members(bundle):
    """The archive's members under gui-forms-sdk/, refusing anything that could land outside it."""
    selected = []
    for entry in bundle.getmembers():
        name = PurePosixPath(entry.name)
        if name.is_absolute() or ".." in name.parts or "\\" in entry.name or ":" in entry.name:
            raise ValueError("Unsafe SDK archive path: " + entry.name)
        if name.parts[:1] != (TOP,):
            raise ValueError("SDK archive entry outside " + TOP + "/: " + entry.name)
        if entry.islnk() or not (entry.isfile() or entry.isdir() or entry.issym()):
            raise ValueError("Unsupported SDK archive entry: " + entry.name)
        if entry.issym():
            target = PurePosixPath(entry.linkname)
            if target.is_absolute() or ".." in target.parts or "\\" in entry.linkname or ":" in entry.linkname:
                raise ValueError("Unsafe SDK archive link: " + entry.name)
        selected.append(entry)
    if not any(PurePosixPath(entry.name) == PurePosixPath(TOP) / CONFIG for entry in selected):
        raise ValueError("The SDK archive has no " + (PurePosixPath(TOP) / CONFIG).as_posix())
    return selected


def restore(platform, archive=None, destination=None):
    """The restored prefix, or None (with the reason printed) when the source must be compiled."""
    lock = json.loads(LOCK.read_text())
    sdk = lock.get("sdks", {}).get(platform)
    if sdk is None:
        print("no reviewed GUI.Forms SDK digest for " + platform + "; compiling the pinned source", flush=True)
        return None
    destination = destination or ROOT / ".build/gui-forms-sdk" / platform
    with tempfile.TemporaryDirectory(prefix="paint-sdk-") as temporary:
        staging = Path(temporary)
        if archive is None:
            if not shutil.which("gh"):
                print("GitHub CLI unavailable; compiling the pinned source", flush=True)
                return None
            result = subprocess.run(["gh", "release", "download", "build-" + lock["commit"], "--repo", lock["repository"],
                                     "--pattern", asset_name(platform), "--dir", str(staging)], check=False)
            archive = staging / asset_name(platform)
            if result.returncode or not archive.is_file():
                print("build-" + lock["commit"] + " has no " + asset_name(platform) + "; compiling the pinned source",
                      flush=True)
                return None
        with archive.open("rb") as stream:
            digest = hashlib.file_digest(stream, "sha256").hexdigest()
        if digest != sdk["sha256"]:
            raise ValueError(asset_name(platform) + " SHA-256 " + digest + " differs from the reviewed lock")
        extracted = staging / "extracted"
        with tarfile.open(archive) as bundle:
            bundle.extractall(extracted, members=validated_members(bundle), filter="data")
        if destination.is_symlink():
            raise ValueError("SDK destination is a symlink")
        if destination.exists():
            shutil.rmtree(destination)
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.move(str(extracted / TOP), str(destination))
    print("restored the GUI.Forms SDK for " + platform + " at " + lock["commit"] + " into " + str(destination), flush=True)
    return destination


def record(platforms):
    lock = json.loads(LOCK.read_text())
    listing = subprocess.run(["gh", "release", "view", "build-" + lock["commit"], "--repo", lock["repository"],
                              "--json", "assets"], check=True, capture_output=True, text=True)
    digests = {asset["name"]: asset.get("digest") or "" for asset in json.loads(listing.stdout)["assets"]}
    sdks = lock.setdefault("sdks", {})
    for platform in platforms:
        digest = digests.get(asset_name(platform), "")
        if not digest.startswith("sha256:"):
            raise SystemExit("build-" + lock["commit"] + " has no SHA-256 for " + asset_name(platform))
        sdks[platform] = {"asset": asset_name(platform), "sha256": digest.removeprefix("sha256:")}
    LOCK.write_text(json.dumps(lock, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    restoring = commands.add_parser("restore")
    restoring.add_argument("platform", choices=PLATFORMS)
    restoring.add_argument("--archive", type=Path)
    restoring.add_argument("--github-env", action="store_true")
    recording = commands.add_parser("record")
    recording.add_argument("platforms", nargs="+", choices=PLATFORMS)
    args = parser.parse_args()
    if args.command == "record":
        record(args.platforms)
        return
    prefix = restore(args.platform, args.archive)
    if prefix is not None and args.github_env:
        with open(os.environ["GITHUB_ENV"], "a", encoding="utf-8") as output:
            output.write("PAINT_GUI_FORMS_SDK=" + prefix.resolve().as_posix() + "\n")


if __name__ == "__main__":
    sys.exit(main())
