# Pinned import-only dependencies. The application continues to export its
# native raster formats. Every codec is a static archive linked into the one
# program module (RAINSTAR_SYSTEM_CODECS OFF, the default): libtiff and
# libwebp are fetched at pinned commits and built here; dav1d is built by
# libavif's own LocalDav1d module at libavif v1.4.2's pin, which needs meson
# and ninja on the build host (and nasm for x86-64 assembly).
#
# Outputs: RAINSTAR_TIFF_TARGET, RAINSTAR_WEBP_TARGET (linked by paint_core),
# WEBP_INCLUDE_DIR (the directory holding webp/decode.h) and the avif target.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

# Writes the meson cross file for dav1d in the browser build (Emscripten,
# wasm32) and sets `out` to its path. Without one, LocalDav1d's meson built
# dav1d for the build machine (arm64 objects) and the program's link found
# none of its symbols. The compilers are the emsdk's emcc and emar, with this
# build's C flags (cmake/emscripten.cmake: -pthread, -msimd128, the exception
# and longjmp settings), so dav1d's threads and objects match the program's.
# dav1d has no WebAssembly assembly: enable_asm selects none for wasm32.
function(rainstar_dav1d_emscripten_cross_file out)
  separate_arguments(c_args NATIVE_COMMAND "${CMAKE_C_FLAGS} ${CMAKE_C_FLAGS_RELEASE}")
  set(quoted "")
  foreach(word IN LISTS c_args)
    list(APPEND quoted "'${word}'")
  endforeach()
  list(JOIN quoted ", " c_args_meson)
  set(file "${CMAKE_BINARY_DIR}/dav1d-emscripten.meson")
  file(WRITE "${file}" "[binaries]
c = '${EMSCRIPTEN_ROOT_PATH}/emcc'
ar = '${EMSCRIPTEN_ROOT_PATH}/emar'
strip = 'true'

[built-in options]
c_args = [${c_args_meson}]
c_link_args = [${c_args_meson}]

[properties]
# The sanity program is a .js file the build machine does not run.
needs_exe_wrapper = true

[host_machine]
system = 'emscripten'
cpu_family = 'wasm32'
cpu = 'wasm32'
endian = 'little'
")
  set(${out} "${file}" PARENT_SCOPE)
endfunction()

# This build's C flags as Meson's compiler takes them, a list in `out`.
function(rainstar_dav1d_c_args out)
  separate_arguments(c_args NATIVE_COMMAND "${CMAKE_C_FLAGS}")
  # Meson drops an -isystem that names one of the compiler's default include
  # directories, and clang's resource directory is one, so the toolchain's
  # -nostdinc and -isystem <resource>/include become -nostdlibinc: the
  # system directories go, and clang's own headers stay.
  execute_process(COMMAND "${CMAKE_C_COMPILER}" --target=${CMAKE_C_COMPILER_TARGET} -print-resource-dir
    OUTPUT_VARIABLE resource_dir OUTPUT_STRIP_TRAILING_WHITESPACE)
  file(TO_CMAKE_PATH "${resource_dir}/include" resource_include)
  set(kept "")
  set(after_isystem FALSE)
  foreach(word IN LISTS c_args)
    file(TO_CMAKE_PATH "${word}" word_path)
    if(after_isystem)
      set(after_isystem FALSE)
      if(NOT word_path STREQUAL resource_include)
        list(APPEND kept "-isystem" "${word}")
      endif()
    elseif(word STREQUAL "-isystem")
      set(after_isystem TRUE)
    elseif(word STREQUAL "-nostdinc")
      list(APPEND kept "-nostdlibinc")
    else()
      list(APPEND kept "${word}")
    endif()
  endforeach()
  set(${out} "${kept}" PARENT_SCOPE)
endfunction()

# The words of a list as the items of a Meson array, in `out`. Meson takes each item as one argument.
function(rainstar_meson_items out)
  set(quoted "")
  foreach(word IN LISTS ARGN)
    string(REPLACE "\\" "/" word "${word}")
    string(REPLACE "'" "\\'" word "${word}")
    list(APPEND quoted "'${word}'")
  endforeach()
  list(JOIN quoted ", " quoted)
  set(${out} "${quoted}" PARENT_SCOPE)
endfunction()

# Writes the meson cross file for dav1d on x86_64- or aarch64-pc-windows-msvc
# (the own runtime; GUI.Forms' toolchain file sets CMAKE_SYSTEM_PROCESSOR to
# AMD64 or ARM64 from its target) and sets `out` to its path. Meson takes each array element as one
# argument, so the flags CMake holds as command lines are split into words.
function(rainstar_dav1d_cross_file out)
  rainstar_dav1d_c_args(c_args)
  separate_arguments(link_args NATIVE_COMMAND "${CMAKE_EXE_LINKER_FLAGS} ${CMAKE_C_STANDARD_LIBRARIES}")
  rainstar_meson_items(c_args_meson ${c_args})
  rainstar_meson_items(link_args_meson ${link_args})
  # Meson's CPU family names: x86_64 and aarch64 (its reference tables).
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$")
    set(cpu_family "aarch64")
  else()
    set(cpu_family "x86_64")
  endif()
  set(file "${CMAKE_BINARY_DIR}/dav1d-windows-msvc-own.meson")
  file(WRITE "${file}" "[binaries]
c = ['${CMAKE_C_COMPILER}', '--target=${CMAKE_C_COMPILER_TARGET}']
c_ld = 'lld'
ar = '${CMAKE_AR}'
nasm = 'nasm'

[built-in options]
# No Microsoft runtime: meson would otherwise compile with -fms-runtime-lib=dll,
# which names msvcrt in every object.
b_vscrt = 'none'
c_args = [${c_args_meson}]
c_link_args = [${link_args_meson}]

[properties]
needs_exe_wrapper = false

[host_machine]
system = 'windows'
cpu_family = '${cpu_family}'
cpu = '${cpu_family}'
endian = 'little'
")
  set(${out} "${file}" PARENT_SCOPE)
endfunction()

# Writes the meson cross file for dav1d on macOS built from STXlib's declarations (cmake/macos-from-linux.cmake)
# or on Linux built from a sysroot (GUI.Forms' cmake/llvm-linux.cmake) and sets `out` to its path. On any host
# meson then uses this build's compiler, target, headers and link line, and nothing of the host's.
function(rainstar_dav1d_unix_cross_file out)
  rainstar_dav1d_c_args(c_args)
  separate_arguments(link_args NATIVE_COMMAND "${CMAKE_EXE_LINKER_FLAGS} ${CMAKE_C_STANDARD_LIBRARIES}")
  if(APPLE)
    set(system "darwin")
    set(root "-isysroot" "${CMAKE_OSX_SYSROOT}")
    # Meson asks by linking which functions exist, without the launcher that names a program's imports.
    list(APPEND link_args "${STXMAC_SYSTEM_STUB}")
    # clang's own headers come first, as in the toolchain's flags: its <limits.h> includes the system's.
    # rainstar_dav1d_c_args leaves clang's folder to clang, which reads it after every -isystem.
    list(TRANSFORM c_args REPLACE "^-isystem$" "-idirafter")
  else()
    set(system "linux")
    set(root "--sysroot=${CMAKE_SYSROOT}")
  endif()
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    set(cpu_family "aarch64")
  else()
    set(cpu_family "x86_64")
  endif()
  rainstar_meson_items(c_args_meson ${root} ${c_args})
  rainstar_meson_items(link_args_meson ${root} ${link_args})
  set(file "${CMAKE_BINARY_DIR}/dav1d-${system}.meson")
  file(WRITE "${file}" "[binaries]
c = ['${CMAKE_C_COMPILER}', '--target=${CMAKE_C_COMPILER_TARGET}']
ar = '${CMAKE_AR}'
nasm = 'nasm'

[built-in options]
c_args = [${c_args_meson}]
c_link_args = [${link_args_meson}]

[properties]
needs_exe_wrapper = true

[host_machine]
system = '${system}'
cpu_family = '${cpu_family}'
cpu = '${cpu_family}'
endian = 'little'
")
  set(${out} "${file}" PARENT_SCOPE)
endfunction()

if(RAINSTAR_SYSTEM_CODECS)
  message(WARNING "RAINSTAR_SYSTEM_CODECS links installed codec libraries; this program is not shippable.")
  find_package(PkgConfig QUIET)
  find_package(TIFF REQUIRED)
  set(RAINSTAR_TIFF_TARGET TIFF::TIFF)
  find_package(WebP CONFIG QUIET)
  if(TARGET WebP::webp)
    set(RAINSTAR_WEBP_TARGET WebP::webp)
  else()
    find_path(WEBP_INCLUDE_DIR webp/decode.h REQUIRED)
    find_library(WEBP_LIBRARY NAMES webp REQUIRED)
    set(RAINSTAR_WEBP_TARGET ${WEBP_LIBRARY})
  endif()
  set(AVIF_CODEC_DAV1D SYSTEM CACHE STRING "" FORCE)
else()
  # The reduced TIFF surface. win32-io would make libtiff's own sources see
  # thandle_t as a Win32 HANDLE while our TIFFClientOpen callbacks see void*:
  # a call through a mismatched function type. Plan Paint opens TIFF only
  # from memory.
  foreach(option tiff-tools tiff-tests tiff-contrib tiff-docs tiff-cxx tiff-install
                 tiff-opengl win32-io
                 ccitt packbits lzw thunder next logluv mdi zlib libdeflate pixarlog jpeg old-jpeg jpeg12
                 jbig lerc lzma zstd webp)
    set(${option} OFF CACHE BOOL "" FORCE)
  endforeach()
  set(CMAKE_DISABLE_FIND_PACKAGE_Deflate ON CACHE BOOL "" FORCE)
  set(HAVE_JPEGTURBO_DUAL_MODE_8_12 OFF CACHE INTERNAL "" FORCE)
  set(JPEG_DUAL_MODE_8_12 OFF CACHE INTERNAL "" FORCE)
  set(tiff-static ON CACHE BOOL "" FORCE)
  # v4.7.2 (the tag object f1cabd54 points at this commit).
  FetchContent_Declare(tiff
    GIT_REPOSITORY https://gitlab.com/libtiff/libtiff.git
    GIT_TAG d01a94be176f5f6a87f7ee1c0b32e65416aa2b4d)
  FetchContent_MakeAvailable(tiff)
  set(RAINSTAR_TIFF_TARGET TIFF::tiff)

  # libwebp at the revision scripts/build-macos-codecs.sh built shared until
  # 2026-11-15; only the decoder library is used (src/codecs.cpp includes
  # webp/decode.h). The target "webp" is static because BUILD_SHARED_LIBS is
  # OFF above.
  foreach(option WEBP_BUILD_ANIM_UTILS WEBP_BUILD_CWEBP WEBP_BUILD_DWEBP WEBP_BUILD_GIF2WEBP
                 WEBP_BUILD_IMG2WEBP WEBP_BUILD_VWEBP WEBP_BUILD_WEBPINFO WEBP_BUILD_WEBPMUX
                 WEBP_BUILD_EXTRAS WEBP_BUILD_WEBP_JS WEBP_BUILD_FUZZTEST WEBP_BUILD_LIBWEBPMUX)
    set(${option} OFF CACHE BOOL "" FORCE)
  endforeach()
  FetchContent_Declare(webp
    GIT_REPOSITORY https://chromium.googlesource.com/webm/libwebp
    GIT_TAG 4fa21912338357f89e4fd51cf2368325b59e9bd9)
  FetchContent_MakeAvailable(webp)
  set(RAINSTAR_WEBP_TARGET webp)
  set(WEBP_INCLUDE_DIR "${webp_SOURCE_DIR}/src")

  # LocalDav1d runs meson during configure; the environment carries the
  # minimum macOS version to its compiler, as CMAKE_OSX_DEPLOYMENT_TARGET does
  # for ours (template_harness/harness/audit_macos_minimum.py checks the
  # package).
  if(APPLE AND CMAKE_OSX_DEPLOYMENT_TARGET)
    set(ENV{MACOSX_DEPLOYMENT_TARGET} "${CMAKE_OSX_DEPLOYMENT_TARGET}")
  endif()
  set(AVIF_CODEC_DAV1D LOCAL CACHE STRING "" FORCE)
  # Windows: x86_64- or aarch64-pc-windows-msvc on GUI.Forms' own runtime. LocalDav1d
  # runs meson at build time and passes CROSS_FILE as --cross-file when it is
  # set (libavif cmake/Modules/LocalDav1d.cmake). This cross file gives meson
  # this build's compiler, target, headers and link line, so dav1d reads the
  # own runtime and nothing else, as the program does.
  if(WIN32 AND GUI_FORMS_MSVC_RUNTIME STREQUAL "OWN")
    rainstar_dav1d_cross_file(CROSS_FILE)
  elseif(EMSCRIPTEN)
    rainstar_dav1d_emscripten_cross_file(CROSS_FILE)
  elseif((APPLE AND STXMAC_API) OR (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND GUI_FORMS_LINUX_SYSROOT))
    rainstar_dav1d_unix_cross_file(CROSS_FILE)
    # For macOS on a host of another processor LocalDav1d writes a cross file for Apple's SDK over this one.
    set(rainstar_host_processor "${CMAKE_HOST_SYSTEM_PROCESSOR}")
    set(CMAKE_HOST_SYSTEM_PROCESSOR "${CMAKE_SYSTEM_PROCESSOR}")
  endif()
endif()

foreach(codec AOM LIBGAV1 RAV1E SVT AVM)
  set(AVIF_CODEC_${codec} OFF CACHE STRING "" FORCE)
endforeach()
foreach(option AVIF_BUILD_APPS AVIF_BUILD_TESTS AVIF_BUILD_EXAMPLES AVIF_ENABLE_GTEST AVIF_LIBYUV AVIF_LIBSHARPYUV)
  set(${option} OFF CACHE STRING "" FORCE)
endforeach()
FetchContent_Declare(avif
  URL https://codeload.github.com/AOMediaCodec/libavif/tar.gz/refs/tags/v1.4.2
  URL_HASH SHA256=2b645287340ba5a631d268b551dc2d72bd73ac33335962dd36dcdb6d8366921d
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(avif)
unset(CROSS_FILE)
if(DEFINED rainstar_host_processor)
  set(CMAKE_HOST_SYSTEM_PROCESSOR "${rainstar_host_processor}")
  unset(rainstar_host_processor)
endif()

