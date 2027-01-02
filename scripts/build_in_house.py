"""Build and package Plan Paint over the GUI.Forms tapeout its pin names.

    python3 scripts/build_in_house.py                     every target in turn
    python3 scripts/build_in_house.py --target linux-x64  one target

The in-house build: it links the GUI.Forms SDK that template_harness's
harness/tapeout.py keeps for the commit third_party/gui-forms.lock.json pins,
compiles Plan Paint's own sources alone, and packages them with this
repository's packager into dist/<target>. It builds that tapeout first
when it is missing, and fails when a toolkit source was compiled in its own
build. GitHub's workers build with their own
workflows instead. template_harness is found through
HARNESS_TAPEOUT_TOOLS (its harness/ folder), else in or beside this checkout.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import sys

ROOT: Path = Path(__file__).resolve().parents[1]


def harness_folder() -> Path:
    candidates: list[Path] = [ROOT / 'template_harness/harness', ROOT.parent / 'template_harness/harness']
    if os.environ.get('HARNESS_TAPEOUT_TOOLS'):
        candidates.insert(0, Path(os.environ['HARNESS_TAPEOUT_TOOLS']))
    folder: Path
    for folder in candidates:
        if (folder / 'tapeout_app.py').is_file():
            return folder
    raise SystemExit('No template_harness with harness/tapeout_app.py: set HARNESS_TAPEOUT_TOOLS to its harness folder')


sys.path.insert(0, str(harness_folder()))
import tapeout_app  # noqa: E402
from tapeout_app import App, Built  # noqa: E402
from release_version import project_version  # noqa: E402


def options(built: Built) -> list[str]:
    return ['-DRAINSTAR_SYSTEM_CODECS=OFF', '-DPAINT_RELEASE_VERSION=' + built.version]


def package(built: Built) -> list[list[str]]:
    command: list[str] = [sys.executable, '-B', str(ROOT / f'scripts/package-{built.system}.py'),
                          '--build', str(built.build), '--output', str(built.output), '--gui-forms-sdk', str(built.sdk),
                          '--version', built.version]
    if built.system == 'linux':
        # Raises when the program needs a library the target's system does not have, or has a run path.
        print('Plan Paint needs ' + tapeout_app.package_depends(built, ('plan-paint',)), flush=True)
        command += ['--target', built.target, '--checked-against-sysroot']
    elif built.system == 'windows':
        command += ['--arch', built.arch]
    else:
        command += ['--runtime', str(built.runtime)]
    return [command]


APP: App = App(name='plan-paint', root=ROOT, targets=('plan-paint',), options=options, package=package,
               version=project_version)

if __name__ == '__main__':
    raise SystemExit(tapeout_app.main(APP))
