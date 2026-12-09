#!/bin/sh
set -eu
# The target CI names (HARNESS_WINDOWS_ARCH: x64 or arm64), x64 when unset.
exec sh scripts/native-build.sh all "windows-${HARNESS_WINDOWS_ARCH:-x64}"
