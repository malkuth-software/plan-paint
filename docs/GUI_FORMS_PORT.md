# Plan Paint native build

Plan Paint links the prebuilt SDK of a green [GUI.Forms](https://github.com/malkuth-software/gui_forms)
build at or above the minimum version in `devkit.toml`, resolved by the GUI.Forms
devkit's harness (`.devkit/`, pinned by `harness.lock`).
Application sources link `GUIForms::Application`; its shared `GUIForms::Threading`
dependency is shipped alongside it. Never also link static Core, Controls or
Drawing into the native application.

## Toolchain and source

Use CMake 3.25+, Ninja, Meson, Python 3.11+ and LLVM **23.1.7** (and NASM
on x86-64 hosts, for dav1d's assembly). A shipped program is one module that
imports only system libraries, so every codec is a static archive built from
pinned source by the product's own CMake (`cmake/ImportFormats.cmake`): the
reduced libtiff 4.7.2 profile and libwebp 1.6.0 at pinned commits, dav1d
through libavif 1.4.2's `AVIF_CODEC_DAV1D=LOCAL` at libavif's own pin, and
libavif by archive hash (SVG structure is read with STXlib's `stxlib::xml`,
which ships beside GUI.Forms, and drawn by GUI.Forms' stx_svg reader). No codec package is
installed. `-DRAINSTAR_SYSTEM_CODECS=ON` links installed libtiff, libwebp and
dav1d for a quick development tree; that program is not shippable.

Every package script runs `scripts/check_system_libraries.py` on the program
first: `otool -L` on macOS must show only `/System/` and `/usr/lib/`, the
ELF `NEEDED` entries must be the C library and the X11, ATK and GLib
libraries GUI.Forms' Linux host uses (and `ldd` must resolve each one in a
system directory), and the Windows imports must be system DLLs. macOS admits the shared libc++, libc++abi and libunwind only
while the harness toolchain found no static archives in the runtime tree
(`HARNESS_STATIC_CXX_RUNTIME` OFF); with the archives it links them, as Linux
and Windows do.

| Platform | Compiler distribution | Build/runtime contract |
| --- | --- | --- |
| Windows x64 | LLVM 23.1.7's own windows-msvc archive (the devkit harness's `windows_toolchain.json`) | Windows 10, x86_64-pc-windows-msvc on STXlib's own runtime with static libc++ |
| macOS arm64 | LLVM's own 23.1.7 release archive on the Linux build host, STXlib's `cmake/macos-from-linux.cmake` | macOS 14 target with the runtimes STXlib builds from its declarations |
| Linux x64 / arm64 | LLVM's own 23.1.7 release archive (the devkit harness's `harness/linux_llvm.py`) on Ubuntu 24.04 | Ubuntu 24.04 system ABI, X11/XWayland |

Put the selected compiler first in PATH and use `clang`/`clang++` for C,
C++ and Objective-C++. A new compiler requires a fresh build directory.
No MinGW, MSYS2, Visual C++ tools or Windows SDK headers enter the Windows build.

Windows CI restores the tools the devkit harness pins in
`harness/harness/windows_toolchain.json` (LLVM's, CMake's, Ninja's and
ccache's own release archives, checked by size and sha256) with the devkit's
`.github/actions/windows-tools`, and runs the steps on the runner's Git Bash.
Meson and NASM, which dav1d's build needs, are their projects' own release
files pinned by size and sha256 in `scripts/windows_build_tools.json`
(`scripts/windows_build_tools.py restore`).

GUI.Forms is pinned by a minimum version in `devkit.toml` (major, `minimum`
and `minimum_revision`). The build tools shared with the other Malkuth
products (the GUI.Forms resolver, the build guard, the toolchain extraction,
the runtime builders and validators, and the LLVM 23 CMake toolchain file)
come from the GUI.Forms devkit, `gui_forms_devkit`, at the commit
`harness.lock` pins, checked out at `.devkit/` inside the checkout;
`harness.toml` is Plan Paint's project file for its tools. The resolver takes
the newest green GUI.Forms build at or above the pin and unpacks its SDK at
`.sdk/gui-forms-sdk`; the build links it and compiles none of GUI.Forms.
On Windows the toolchain is GUI.Forms' own-runtime one at the resolved
commit (the devkit's `.github/actions/windows-own-runtime`), passed to the
recipe as `PAINT_TOOLCHAIN`:

```sh
git clone https://github.com/malkuth-software/gui_forms_devkit.git .devkit
python3 .devkit/harness/harness/lock.py checkout .devkit
python3 .devkit/harness/harness/resolve_gui_forms.py resolve --devkit devkit.toml --workspace .
python3 .devkit/harness/harness/resolve_gui_forms.py fetch --platform windows-x64 --workspace .
sh scripts/native-build.sh configure windows-x64
cmake --build .build/native/app --parallel 2
cmake --build .build/native/app --target check
cmake --build .build/native/app --target paint-package
python3 scripts/smoke-package.py dist/PlanPaint/plan-paint.exe
```

`scripts/check_pins.py` checks the pins: `devkit.toml` and `harness.lock`
are well formed, no source pin of GUI.Forms is left, and every GUI.Forms
checkout in a workflow takes the resolved revision. The browser build
(`.github/workflows/web.yml`) is the one place GUI.Forms compiles: no web SDK
is published, so `scripts/fetch-gui-forms.py` checks GUI.Forms' source out
at the resolved commit, with `template_harness` beside it at GUI.Forms' own
`harness.lock` commit.

The shared `scripts/native-build.sh` recipe accepts `configure`, `build`,
`test`, `package` or `all`, followed by a platform name from the table
(`windows-x64`, `macos-arm64`, `linux-x64`, `linux-arm64`). `PAINT_BUILD_DIR`
selects an alternative build directory and `BUILD_JOBS` controls concurrency.
The `ci-*.sh` wrappers call this same recipe. The workflow supplies dependencies
and the SDK, caches fetched dependency sources, then saves compiler objects
immediately after a successful build.
Its `Plan Paint CI summary` job always reports and passes only when every
other job passed; it is the check branch protection requires.

The [workflow](../.github/workflows/build.yml) contains the complete commands.
Linux tests and the packaged startup check run under Xvfb.

macOS arm64 is built on the Linux build host against the macOS SDK, with
STXlib's `cmake/macos-from-linux.cmake`, the runtimes STXlib builds from its
generated declarations at `.build/toolchain/llvm-23.1.7-macos14`
(GUI.Forms' `tools/macos_cross.py prepare` at the resolved commit) and the
build-time tools of the linux-x64 SDK; a Mac then packages the tree.
Homebrew's prebuilt libc++ is not the application runtime. Packaging follows the dependency closure, copies the
runtime notices and rejects binaries whose minimum exceeds macOS 14.
Codec libraries must also satisfy that minimum; a successful build on a
newer machine alone does not establish macOS 14 compatibility.

Compiler caches live in `.ccache`, with `CCACHE_BASEDIR` at the workspace and
`CCACHE_COMPILERCHECK=content`. All C/C++/Objective-C++ launchers use ccache.
Headers, compiler content and options retain normal validation. Compiler or
SDK differences legitimately miss. No cache hit substitutes for platform tests.

For an already installed matching SDK, omit `RAINSTAR_TOOLKIT_SOURCE_DIR` and
set `GUIForms_DIR` to its `lib/cmake/GUIForms` directory. Use its same LLVM
22 toolchain and runtime. Configuration checks the required LiveSurface and
native control APIs. Source builds use public toolkit targets directly and
do not rebuild its gallery or proving tests. Toolkit tests are the provider's
responsibility; Paint's editing, numerical and native-host tests are consumer gates.

Windows build outputs stage both toolkit DLLs beside Paint and its UI tests.
Packaging computes the transitive runtime closure. The interface faces are
compiled into GUI.Forms (font pack stage 4), so packages carry only their
licences, in `licenses/fonts`. The canvas text tool's faces are Plan Paint's
own (`assets/fonts/cairo-unicode`, `assets/fonts/poster`), shipped in `fonts`.
`RAINSTAR_LEGACY_UI=ON` retains the deprecated SDL/ImGui frontend for historical
comparison; it is excluded from release packages.

## Platform behavior

| Platform | Window and input host | Desktop integration |
| --- | --- | --- |
| macOS ARM64 | AppKit, native fullscreen, native file dialogs and clipboard | Native print/page setup, Image Capture and desktop background services |
| Windows x64 | Win32, GDI presentation, native dialogs, DIB/private RGBA clipboard | Native print/page setup, acquisition and desktop background services; Wine runtime checks also cover the application |
| Linux x64 / ARM64 | X11; works in XWayland sessions, including Weston; dwm and twm checked | Retained GUI.Forms file dialogs, cross-process PNG/RGBA/text clipboard, Xdnd file drops; optional CUPS printing and scanner/desktop services |

The Linux host currently uses one X screen at scale 1. It does not implement a
native Wayland protocol backend, RandR monitor changes, mixed-DPI displays or
Linux accessibility publication. A Wayland desktop must provide XWayland.
Linux print setup submits a fitted, alpha-flattened PostScript page to the
configured `lp` service. Tests rasterize the output with Ghostscript and verify
orientation, margins and pixel quadrants. Physical printer output and every
scanner/desktop combination have not been verified. Missing optional desktop
services produce an error rather than reporting success.

New Linux archives carry the program alone (owner, 2026-11-15: no build
against any distribution's copies): the desktop's glibc, X11 or XWayland, ATK
and GLib are used at run time, and no library, loader or X11 locale data is
copied. Run the top-level `Plan Paint` launcher and retain the complete
directory. Previously released 1.1.4 musl archives are unchanged. No package manager or network connection is needed to draw, use help,
open or save pictures. The Mac application is signed ad hoc; the installer is
unsigned and not Developer ID notarized.

## Document and display ownership

Paint retains straight-alpha RGBA pixels, meaningful RGB under zero alpha,
selection state, tool transactions, undo history and format metadata. Its display cache uses GUI.Forms `LiveSurface` leases in the native channel
order. Small strokes update only the changed source region, preserving the
previous frame. An opaque viewport buffer composites transparency and samples
zoom at physical pixel resolution, preserving nearest-neighbor pixel edges
on Windows, macOS and Linux. Unchanged repaints reuse this buffer.
The canvas declares opaque control coverage because it paints its entire
background. Document alpha and hidden RGB remain unchanged. Rotated views
and selection overlays retain registered transparent images: the pinned
Windows live presenter copies instead of blending these surfaces.
Selections and shape previews publish the composed image. While a selection is
rotating or resizing, a separate viewport-bounded overlay shows the transformed
pixels immediately. Its temporary bilinear display samples never enter document
history; release commits the CONV result from the unchanged original samples.

The derived canvas uses normal routed pointer input, focus, capture, and clipped
paint overlays. Compound controls establish children in `initialize_control_tree`.
CONV preparation runs outside the UI thread, posts completion through the toolkit
dispatcher, and rejects stale generations. Closing or cancelling an operation
preserves lifetime boundaries.

The ribbon provides Home, View, Materials, Atlas and context-sensitive tool pages.
Selection includes mesh, rotation, placement and cancellation. Stamp Scale and
Angle labels support scrubbing. The help sidebar is bundled locally. Printing
remains application code over native window ownership; it does not introduce a
second toolkit or renderer.

Zoom-in preserves the image coordinate under the focus. Zoom-out then clamps each
screen translation to `[viewport - image * scale, 0]` while the image exceeds
that viewport dimension. Once an axis fits, its translation is
`(viewport - image * scale) / 2`. Wheel, ribbon commands, status buttons and the
slider share this rule.

## Verification

CTest covers document editing and formats, numerical transforms, RGBA
preservation, input routing and capture, undo, editable curves, branching paths,
selection transforms, stamp reset, pointer-anchored zoom, context ribbon settings,
text placement, modal transactions, asynchronous cancellation, Atlas sequences,
and icon/cursor round trips. The native fixture opens an actual application,
drives canvas input, checks tool/history state, and closes through the host.

`paint-clipboard-native` starts two native Paint processes on the same desktop.
One copies a four-pixel RGBA specimen; the other pastes it and checks exact bytes,
including hidden RGB and partial alpha. The producer then copies its alpha as an
opaque grayscale image, and the consumer verifies the transferred mask. This
exercises Paint's commands and native host services across a process boundary.
The four-platform CI matrix enables it with `PAINT_CLIPBOARD_TEST_ISOLATED=1`.
Ordinary local CTest runs report this test as skipped; enable it only on a test
desktop whose clipboard is available for the exchange. Both processes remain
alive while data is transferred, including X11 selection-owner requests.

The toolkit's Linux integration tests exchange large UTF-8 and PNG clipboard
payloads with an external X11 process, exercise INCR transfers and file drops,
and accept actual open/save dialogs. Native app screenshots and interactive
checks complement these tests; a headless test result alone is not a claim that
every desktop service or window-manager configuration was exercised.


Author: Astra
Sponsor: Rainstar

## Automatic publication

The workflow follows PlaySuite's tested-release contract. A prepare job chooses
one version for the application, bundle metadata and every package. Main builds
use `major.minor.(baseline patch + workflow run number)`; reruns retain their
version. Explicit `v*` tags must match the baseline series and cannot predate it.
PRs and ordinary manual runs build the baseline without publishing. A manual
run with `publish=true` can publish from main.

After all four platform jobs pass, the release job verifies the exact package
set, writes SHA256SUMS, tags the tested commit and uploads into a draft before
publishing. It rejects conflicting tags, leaves existing public releases
unchanged, and skips a main run superseded by a newer commit. Only this job
receives repository write permission. The latest release link always leads to
the current published downloads.

## In-house builds

`python3 scripts/build_in_house.py` builds and packages Plan Paint for every target in turn, and `--target <target>` for one; a target that fails is named and the others go on, and the command then fails. It takes the GUI.Forms SDK for `third_party/gui-forms.lock.json` from the build host's tapeouts and, when it is missing, builds it first, which compiles only what changed since the kept build (template_harness `docs/tapeout-setup.md` sets the host up). The application's own build fails if a GUI.Forms, stx or STXlib source was compiled. The packages go to `dist/<target>`, with `tapeout.json` naming what they were made from. Targets are `linux-x64`, `linux-arm64`, `macos-arm64` and `windows-x64`. For macOS the output is one `*.macos-input.tar.gz` for each application, not yet signed: template_harness's `harness/macos_release.py send` puts it on the draft release, and the workflow `macos-package.yml` signs it and makes the packages with Apple's tools.

It needs a template_harness checkout that has `harness/tapeout_app.py` (in or beside this checkout, or named by `HARNESS_TAPEOUT_TOOLS`) and this host's tapeout configuration; template_harness's `docs/adopting.md`, "One tapeout for every application", describes both. GitHub's workers use their own workflows.
