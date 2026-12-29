#!/bin/sh
# Shared native source/build/cache contract. Invoke from the repository root.
set -eu
action=${1:-all}
platform=${2:?Supply windows-x64, windows-arm64, macos-arm64, linux-x64 or linux-arm64}
build=${PAINT_BUILD_DIR:-.build/native/app}
jobs=${BUILD_JOBS:-2}
# Every native build links the prebuilt GUI.Forms SDK at .sdk/gui-forms-sdk
# (devkit.toml, resolved and fetched by the devkit harness's
# resolve_gui_forms.py) and compiles none of GUI.Forms: CMakeLists.txt
# includes the harness's build guard, which stops a build that would.
#
# macos-arm64 on the Linux build host (owner ruling, 2026-12-23: the build host
# builds every macOS target, a Mac only packages and runs what it built):
# STXlib's cmake/macos-from-linux.cmake against the macOS SDK, set up by
# GUI.Forms' tools/macos_cross.py prepare at the resolved commit (build.yml),
# with the build-time tools of the linux-x64 SDK (.sdk/host-gui-forms-sdk).
# Every tree is configured and built through the fixed root /tmp/macos-nuc/src,
# the workspace on both machines, so the paths CMake recorded hold on the Mac.
cross_macos=false
if [ "$platform" = macos-arm64 ] && [ "$(uname -s)" = Linux ]; then
  cross_macos=true
  test -d /tmp/macos-nuc/src || { echo "No fixed root /tmp/macos-nuc/src: run gui_forms/tools/macos_cross.py prepare first" >&2; exit 1; }
  cd /tmp/macos-nuc/src
  # The build guard asks for the workspace as CMake names it: the root.
  export CCACHE_DIR="$PWD/.ccache" CCACHE_BASEDIR="$PWD"
fi
export CCACHE_DIR="${CCACHE_DIR:-$PWD/.ccache}"
export CCACHE_BASEDIR="${CCACHE_BASEDIR:-$PWD}"
export CCACHE_COMPILERCHECK=content
# The harness toolchain file reads the LLVM runtime prefix from
# <HARNESS_ENV_PREFIX>_LLVM_RUNTIME (harness.toml's env_prefix).
export HARNESS_ENV_PREFIX="${HARNESS_ENV_PREFIX:-PLAN_PAINT}"
if command -v cygpath >/dev/null 2>&1; then
  CCACHE_DIR=$(cygpath -m "$CCACHE_DIR")
  CCACHE_BASEDIR=$(cygpath -m "$CCACHE_BASEDIR")
fi
ccache --max-size=500M
case "$action" in
  configure|all)
    case "$platform" in
      windows-x64|windows-arm64|macos-arm64|linux-x64|linux-arm64) ;;
      *) echo "Unsupported native platform: $platform" >&2; exit 1 ;;
    esac
    test -f .sdk/gui-forms-sdk/devkit-sdk.json || {
      echo "No GUI.Forms SDK at .sdk/gui-forms-sdk: run the devkit harness's resolve_gui_forms.py resolve, then fetch --platform $platform" >&2
      exit 1
    }
    set -- -DPAINT_RELEASE_VERSION="${PAINT_RELEASE_VERSION:-$(python3 scripts/release_version.py)}"
    # The codecs are static archives from pinned sources (cmake/ImportFormats.cmake,
    # RAINSTAR_SYSTEM_CODECS OFF): nothing is installed or prebuilt for them.
    if [ "$platform" = windows-x64 ] || [ "$platform" = windows-arm64 ]; then
      # GUI.Forms' own-runtime toolchain at the resolved commit: the toolchain
      # file and its -D settings (the devkit's .github/actions/windows-own-runtime
      # outputs toolchain and cmake-options), as PAINT_TOOLCHAIN.
      : "${PAINT_TOOLCHAIN:?Windows builds on the STXlib own runtime: set PAINT_TOOLCHAIN to -DCMAKE_TOOLCHAIN_FILE=<GUI.Forms cmake/llvm-windows-msvc.cmake> and its options}"
      toolchain=$PAINT_TOOLCHAIN
      compiler_c=$(cygpath -m "$(command -v clang).exe")
      compiler_cxx=$(cygpath -m "$(command -v clang++).exe")
      set -- -DCMAKE_C_COMPILER="$compiler_c" -DCMAKE_CXX_COMPILER="$compiler_cxx" "$@"
    elif [ "$cross_macos" = true ]; then
      # GUI.Forms' cross options (GUI_FORMS_MACOS_TARGET and the STXlib
      # settings prepare wrote), the macOS SDK as the toolchain file's find
      # root, and the Linux build-time tools. The toolchain file names its own
      # compilers: none is given here.
      test -d .sdk/host-gui-forms-sdk || { echo "No linux-x64 SDK at .sdk/host-gui-forms-sdk for the build-time tools" >&2; exit 1; }
      toolchain="$(python3 gui_forms/tools/toolkit_configure.py toolchain) -DSTXMAC_FIND_ROOTS=$PWD/.sdk/gui-forms-sdk -DGUI_FORMS_HOST_TOOLS_DIR=$PWD/.sdk/host-gui-forms-sdk"
    else
      toolchain="-DCMAKE_TOOLCHAIN_FILE=$PWD/.devkit/harness/harness/cmake/llvm.cmake"
      set -- -DCMAKE_C_COMPILER="$(command -v clang)" -DCMAKE_CXX_COMPILER="$(command -v clang++)" "$@"
    fi
    # The toolchain options are words; eval keeps a quoted path in them whole.
    eval "set -- $toolchain \"\$@\""
    cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DRAINSTAR_SYSTEM_CODECS=OFF "$@"
    ;;
esac
case "$action" in
  build|all) cmake --build "$build" --parallel "$jobs"; ccache --show-stats ;;
esac
case "$action" in
  test|all)
    ctest --test-dir "$build" --output-on-failure --timeout 180
    python3 scripts/check-style.py
    python3 -m unittest discover -s tests -p 'test_system_libraries.py'
    ;;
esac
case "$action" in
  package|all)
    # The packages read GUI.Forms' notices and fonts from the SDK the build
    # linked (cmake/GUIFormsFrontend.cmake, paint_package_toolkit). The
    # cross-built macOS tree is packaged on a Mac (scripts/package-macos.py,
    # build.yml application-macos-package).
    if [ "$cross_macos" = true ]; then
      echo "macos-arm64 built on Linux is packaged on a Mac: nothing to do here"
    else
      cmake --build "$build" --target paint-package
    fi

    ;;
esac
case "$action" in configure|build|test|package|all) ;; *) echo "Unknown action: $action" >&2; exit 1 ;; esac

