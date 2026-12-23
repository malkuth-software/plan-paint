#!/usr/bin/env python3
"""Package the native frontend: the program alone, on the desktop's X11 and glibc."""
from pathlib import Path
from release_version import project_version
from font_pack import copy_fonts
from toolkit_resources import copy_toolkit_notices
from check_system_libraries import require_system_libraries
import argparse
import hashlib
import json
import platform
import re
import shutil
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[1]
# The ELF machine (e_machine) of each target.
ELF_MACHINES = {0x3E: "x64", 0xB7: "arm64"}


def elf_architecture(binary):
    """The architecture `binary` was compiled for, from its ELF header; None for any other file."""
    with binary.open("rb") as stream:
        header = stream.read(20)
    if header[:4] != b"\x7fELF":
        return None
    return ELF_MACHINES.get(int.from_bytes(header[18:20], "little"))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build-forms")
    parser.add_argument("--output", default="dist")
    parser.add_argument("--gui-forms-sdk", type=Path, required=True)
    parser.add_argument("--version", default=project_version())
    parser.add_argument("--strip", default="strip", help="Target GNU strip; removes unneeded symbols from packaged copies")
    parser.add_argument("--target", choices=("linux-x64", "linux-arm64"),
                        help="the target the build was for (default: this machine)")
    # The in-house build reads the program's libraries and run path against the
    # target's sysroot (scripts/build_in_house.py), so a package can be made on
    # a host of another architecture, where ldd cannot answer.
    parser.add_argument("--checked-against-sysroot", action="store_true",
                        help="the caller checked the libraries and that there is no run path; ldd and patchelf are not run")
    args = parser.parse_args()
    resolve = not args.checked_against_sysroot
    build = (ROOT / args.build).resolve()
    # template_harness marks a build that is only tried out (harness/tapeout_app.py --trial).
    for folder in (build, build.parent):
        if (folder / "TRIAL").is_file():
            raise SystemExit((folder / "TRIAL").read_text(encoding="utf-8"))
    sdk = args.gui_forms_sdk.resolve()
    source = build / "plan-paint"
    # One module (owner, 2026-11-15): the package carries the program only.
    # NEEDED names only the C library and GUI.Forms' X11, ATK and GLib host
    # libraries, and ldd resolves them in system directories; at run time the
    # desktop's own X11 (or XWayland) and glibc are used. No library, loader
    # or X11 locale data is copied: the package is built against no
    # distribution's copies (STXlib is to carry the C library later).
    require_system_libraries([source], resolve=resolve)
    dependencies = subprocess.check_output(["ldd", str(source)], text=True) if resolve else ""
    if re.search(r"/ld-musl-", dependencies):
        raise RuntimeError("A musl program cannot use the desktop's glibc X11; package a glibc build.")
    architecture = {"aarch64": "arm64", "x86_64": "x64"}.get(platform.machine())
    if args.target:
        architecture = args.target.removeprefix("linux-")
    if architecture is None:
        raise RuntimeError("Unverified package architecture: " + platform.machine())
    compiled = elf_architecture(source)
    if compiled != architecture:
        raise RuntimeError(f"The program is compiled for {compiled} and the package is {architecture}")
    distribution = (ROOT / args.output).resolve()
    bundle = distribution / "PlanPaint"
    if bundle.exists():
        shutil.rmtree(bundle)
    (bundle / "bin").mkdir(parents=True)
    executable = bundle / "bin/plan-paint"
    shutil.copy2(source, executable)
    # A build-tree RUNPATH would point at the builder's directories.
    if resolve:
        subprocess.run(["patchelf", "--remove-rpath", str(executable)], check=True)
    subprocess.run([args.strip, "--strip-unneeded", str(executable)], check=True)
    copy_fonts(sdk, bundle / "bin/fonts", bundle / "licenses/fonts")
    shutil.copytree(ROOT / "languages", bundle / "bin/languages", ignore=shutil.ignore_patterns("*.md"))
    launcher = bundle / "Plan Paint"
    launcher.write_text(
        '#!/bin/sh\nset -eu\n'
        'app_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\n'
        'exec "$app_dir/bin/plan-paint" "$@"\n')
    launcher.chmod(0o755)
    for name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
        shutil.copy2(ROOT / name, bundle)
    shutil.copy2(ROOT / "packaging/README.txt", bundle / "README.txt")
    shutil.copytree(ROOT / "packaging/licenses", bundle / "licenses", dirs_exist_ok=True)
    copy_toolkit_notices(sdk, bundle / "licenses/GUIForms")
    # The packaged program, as shipped, still resolves only system libraries.
    require_system_libraries([executable], resolve=resolve)
    manifest = {
        "version": args.version, "architecture": architecture,
        "frontend": "GUI.Forms", "window_system": "X11; XWayland on Wayland desktops",
        "loader": "the desktop's glibc",
        "system_libraries": "the desktop's X11 (or XWayland), ATK, GLib and glibc; none are carried",
        "files": {str(path.relative_to(bundle)): hashlib.sha256(path.read_bytes()).hexdigest()
                  for path in sorted(bundle.rglob("*")) if path.is_file()},
    }
    (bundle / "package-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    archive = distribution / f"plan-paint-{args.version}-linux-{architecture}.tar.gz"
    with tarfile.open(archive, "w:gz") as output:
        output.add(bundle, arcname="PlanPaint")
    print(archive)

if __name__ == "__main__":
    main()
