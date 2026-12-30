# libavif v1.4.2's cmake/Modules/LocalDav1d.cmake, patched by FetchContent
# (ImportFormats.cmake, PATCH_COMMAND; run in libavif's source directory).
#
# For an Apple target whose processor is not the host's, LocalDav1d writes
# its own meson cross file (crossfile-apple.meson: a bare clang with -arch and
# -isysroot), replacing the CROSS_FILE this build set. On the Linux build host
# that clang targets the host, so dav1d's configure stops at -arch. The patch
# keeps a CROSS_FILE already set (rainstar_dav1d_macos_cross_file: the
# toolchain's clang with --target and ld64.lld); a build that sets none, a
# Mac's native one included, is as before.
set(file "cmake/Modules/LocalDav1d.cmake")
file(READ "${file}" text)
set(before "    elseif(APPLE)\n        # If we are cross compiling generate the corresponding file to use with meson")
set(after "    elseif(APPLE AND NOT CROSS_FILE)\n        # If we are cross compiling generate the corresponding file to use with meson")
string(FIND "${text}" "${after}" done)
if(done GREATER -1)
  return()
endif()
string(FIND "${text}" "${before}" found)
if(found EQUAL -1)
  message(FATAL_ERROR "${file} no longer holds the Apple cross-file branch this patch keeps CROSS_FILE in")
endif()
string(REPLACE "${before}" "${after}" text "${text}")
file(WRITE "${file}" "${text}")
