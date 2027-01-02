# libavif v1.4.2, patched by FetchContent (ImportFormats.cmake, PATCH_COMMAND;
# run in libavif's source directory). Both patches are for macOS built on the
# Linux build host; a Mac's native build, and every other target, is as before.
#
# 1. cmake/Modules/LocalDav1d.cmake: for an Apple target whose processor is
#    not the host's, LocalDav1d writes its own meson cross file
#    (crossfile-apple.meson: a bare clang with -arch and -isysroot), replacing
#    the CROSS_FILE this build set; on Linux that clang targets the host and
#    dav1d's configure stops at -arch. A CROSS_FILE already set is kept
#    (rainstar_dav1d_macos_cross_file).
# 2. cmake/Modules/merge_static_libs.cmake: for an Apple target the merge into
#    libavif.a runs `xcrun libtool`, which only a Mac has. On another host it
#    takes libavif's ar branch (an MRI script), with --format=darwin for an
#    Apple target, as STXlib's toolchain writes its own archives.
function(patch_once file before after)
  file(READ "${file}" text)
  string(FIND "${text}" "${after}" done)
  if(done GREATER -1)
    return()
  endif()
  string(FIND "${text}" "${before}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR "${file} no longer holds the text this patch changes:\n${before}")
  endif()
  string(REPLACE "${before}" "${after}" text "${text}")
  file(WRITE "${file}" "${text}")
endfunction()

patch_once("cmake/Modules/LocalDav1d.cmake"
  "    elseif(APPLE)\n        # If we are cross compiling generate the corresponding file to use with meson"
  "    elseif(APPLE AND NOT CROSS_FILE)\n        # If we are cross compiling generate the corresponding file to use with meson")
patch_once("cmake/Modules/merge_static_libs.cmake"
  "    if(APPLE)\n        add_custom_command(\n            TARGET \${target}\n            POST_BUILD\n            COMMENT \"Merge static libraries with libtool\""
  "    if(APPLE AND CMAKE_HOST_APPLE)\n        add_custom_command(\n            TARGET \${target}\n            POST_BUILD\n            COMMENT \"Merge static libraries with libtool\"")
patch_once("cmake/Modules/merge_static_libs.cmake"
  "            COMMAND \${CMAKE_AR} -M <script.ar"
  "            COMMAND \${CMAKE_AR} $<$<PLATFORM_ID:Darwin>:--format=darwin> -M <script.ar")
