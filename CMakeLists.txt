cmake_minimum_required(VERSION 3.25)
project(PlanPaint VERSION 1.2.0 LANGUAGES C CXX)
# Every shipped program imports only system DLLs (scripts/check_system_libraries.py).
# On Windows GUI.Forms' toolchain (x86_64-pc-windows-msvc on STXlib's own runtime,
# gui_forms/cmake/llvm-windows-msvc-own.cmake) links libc++ and the runtime
# statically, so the program imports Windows system DLLs and ucrtbase only.
set(PAINT_RELEASE_VERSION "${PROJECT_VERSION}" CACHE STRING "Tested publication version")
if(NOT PAINT_RELEASE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
  message(FATAL_ERROR "PAINT_RELEASE_VERSION must be numeric major.minor.patch")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0" CACHE STRING "Minimum macOS version")
endif()
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# The harness bootstrap's smoke build (projects/plan-paint.toml): only the
# codec-free warp kernel and its test, so a fresh workspace proves its
# toolchain and compiler cache without the image codecs or GUI.Forms. The
# warp kernel and the canvas surface read stxlib::conv (STXlib): when it is
# not on CMAKE_PREFIX_PATH (a workspace without the toolkit), only the image
# code is compiled and there is no test.
option(PLAN_PAINT_SMOKE "Build only the codec-free warp kernel and its test" OFF)
if(PLAN_PAINT_SMOKE)
  enable_testing()
  find_package(stxlib CONFIG QUIET)
  if(TARGET stxlib::algorithms)
    add_library(paint_smoke_core STATIC src/image.cpp src/pixel_buffer.cpp src/warp.cpp src/canvas_surface.cpp)
    target_include_directories(paint_smoke_core PUBLIC src)
    target_link_libraries(paint_smoke_core PUBLIC stxlib::algorithms)
    add_executable(paint-warp-tests tests/warp_tests.cpp)
    target_link_libraries(paint-warp-tests PRIVATE paint_smoke_core)
    add_test(NAME paint-warp COMMAND paint-warp-tests)
  else()
    # The image code keeps its pixels in an STXlib growable block
    # (src/pixel_buffer.hpp), so without STXlib nothing is compiled.
    message(STATUS "stxlib not found: the smoke build compiles nothing")
  endif()
  return()
endif()
option(RAINSTAR_LEGACY_UI "Build the deprecated SDL/ImGui frontend (not released)" OFF)
option(RAINSTAR_GUI_FORMS "Build the native GUI.Forms frontend from pinned source or a matching SDK" ON)
option(RAINSTAR_SYSTEM_SDL "Use installed SDL3 for development" ON)
# GUI.Forms comes prebuilt for every native build: devkit.toml pins it (major
# and floors), the devkit harness (harness.lock, checked out at .devkit/)
# resolves the pin to one green build and unpacks its SDK at
# .sdk/gui-forms-sdk, and nothing of GUI.Forms is compiled here. The
# harness's DevkitBuildGuard.cmake puts that SDK first on the package path,
# compiles through ccache with the environment the SDK was built in, and
# stops a configure or build that would compile GUI.Forms from source or miss
# the SDK, saying why; -DGUI_FORMS_DEVKIT_ALLOW_FULL_BUILD=ON builds anyway.
# The browser build is the one exception: no web SDK is published, so it
# compiles GUI.Forms' source (RAINSTAR_TOOLKIT_SOURCE_DIR), checked out at the
# commit devkit.toml resolves to (web.yml, scripts/fetch-gui-forms.py).
set(RAINSTAR_TOOLKIT_SOURCE_DIR "" CACHE PATH "GUI.Forms source at the resolved commit (the browser build only)")
set(PAINT_DEVKIT_SDK OFF)
if(RAINSTAR_GUI_FORMS AND EMSCRIPTEN)
  if(NOT RAINSTAR_TOOLKIT_SOURCE_DIR)
    message(FATAL_ERROR "The browser build compiles GUI.Forms from source (no web SDK is published): set "
                        "RAINSTAR_TOOLKIT_SOURCE_DIR to GUI.Forms checked out at the commit devkit.toml "
                        "resolves to (scripts/fetch-gui-forms.py)")
  endif()
elseif(RAINSTAR_GUI_FORMS)
  if(RAINSTAR_TOOLKIT_SOURCE_DIR AND NOT GUI_FORMS_DEVKIT_ALLOW_FULL_BUILD)
    message(FATAL_ERROR "A native Plan Paint build links the prebuilt GUI.Forms SDK and compiles none of "
                        "GUI.Forms: leave RAINSTAR_TOOLKIT_SOURCE_DIR unset (only the browser build takes the "
                        "source), or configure with -DGUI_FORMS_DEVKIT_ALLOW_FULL_BUILD=ON to compile it anyway")
  endif()
  if(NOT RAINSTAR_TOOLKIT_SOURCE_DIR)
    set(PAINT_DEVKIT_SDK ON)
  endif()
endif()
if(RAINSTAR_GUI_FORMS)
  # The pin's version floor is what find_package's version means; the major bounds it.
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/devkit.toml" paint_devkit_pin)
  if(NOT paint_devkit_pin MATCHES "minimum = \"([0-9]+\\.[0-9]+\\.[0-9]+)\"")
    message(FATAL_ERROR "devkit.toml names no [gui_forms] minimum")
  endif()
  set(PAINT_GUI_FORMS_MINIMUM "${CMAKE_MATCH_1}")
endif()
if(PAINT_DEVKIT_SDK)
  set(GUI_FORMS_DEVKIT_HARNESS_ROOT "" CACHE PATH
      "The devkit's harness directory, holding harness/cmake/DevkitBuildGuard.cmake")
  if(NOT GUI_FORMS_DEVKIT_HARNESS_ROOT)
    foreach(candidate IN ITEMS "${CMAKE_CURRENT_SOURCE_DIR}/.devkit/harness"
                               "${CMAKE_CURRENT_SOURCE_DIR}/../gui_forms_devkit/harness")
      if(EXISTS "${candidate}/harness/cmake/DevkitBuildGuard.cmake")
        set(GUI_FORMS_DEVKIT_HARNESS_ROOT "${candidate}" CACHE PATH
            "The devkit's harness directory, holding harness/cmake/DevkitBuildGuard.cmake" FORCE)
        break()
      endif()
    endforeach()
  endif()
  if(NOT EXISTS "${GUI_FORMS_DEVKIT_HARNESS_ROOT}/harness/cmake/DevkitBuildGuard.cmake")
    message(FATAL_ERROR "No devkit harness: check gui_forms_devkit out at .devkit/ at the commit harness.lock "
                        "pins, or set GUI_FORMS_DEVKIT_HARNESS_ROOT to a gui_forms_devkit's harness/")
  endif()
  # Windows builds on STXlib's own runtime, as the SDK was built: GUI.Forms'
  # cmake/llvm-windows-msvc.cmake with GUI_FORMS_MSVC_RUNTIME=OWN and its three
  # locations (the devkit's .github/actions/windows-own-runtime cmake-options).
  # Without OWN every executable fails on duplicate std::exception symbols;
  # stop here instead.
  if(CMAKE_CXX_COMPILER_TARGET MATCHES "windows-msvc" AND NOT GUI_FORMS_MSVC_RUNTIME STREQUAL "OWN")
    message(FATAL_ERROR "Plan Paint builds for ${CMAKE_CXX_COMPILER_TARGET} on STXlib's own runtime, as the "
                        "SDK was built: configure with -DGUI_FORMS_MSVC_RUNTIME=OWN and GUI_FORMS_OWN_RUNTIME_SOURCE, "
                        "GUI_FORMS_OWN_RUNTIME_PREFIX and GUI_FORMS_LIBCXX_PREFIX (GUI.Forms' tools/own_runtime.py "
                        "and tools/toolkit_configure.py toolchain)")
  endif()
  set(GUI_FORMS_DEVKIT_WORKSPACE "${CMAKE_CURRENT_SOURCE_DIR}" CACHE PATH
      "The workspace root: it holds .sdk/gui-forms-sdk, .ccache and .ci")
  include("${GUI_FORMS_DEVKIT_HARNESS_ROOT}/harness/cmake/DevkitBuildGuard.cmake")
  gui_forms_devkit_use_sdk()
  gui_forms_devkit_cache_launcher()
endif()
include(FetchContent)
if(RAINSTAR_LEGACY_UI)
  message(DEPRECATION "The SDL/ImGui frontend is retired. Plan Paint 1.0 ships GUI.Forms only.")
  if(RAINSTAR_SYSTEM_SDL)
    find_package(SDL3 CONFIG REQUIRED)
  else()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG release-3.4.0 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(SDL3)
  endif()
endif()
# A shipped program is one module that imports only system libraries (owner
# rule, 2026-11-15), so the import codecs (libtiff, libwebp, dav1d under
# libavif) are built statically from pinned sources by default. The system
# option links installed copies for a quick development tree; its program is
# not shippable, and scripts/check_system_libraries.py refuses its package.
option(RAINSTAR_SYSTEM_CODECS "Link installed libtiff, libwebp and dav1d (development only; not shippable)" OFF)
include(cmake/ImportFormats.cmake)
add_library(paint_core src/sticky_note.cpp vendor/playsuite-paper/paper.cpp src/localization.cpp src/localization_platform.cpp src/gradient.cpp src/recovery.cpp src/dither.cpp src/spirograph.cpp src/carpet.cpp src/canvas_backing.cpp src/desktop.cpp src/safe_file.cpp src/warp_session.cpp src/text.cpp src/text_session.cpp src/font_inventory.cpp src/image.cpp src/pixel_buffer.cpp src/color_palette.cpp src/color_tools.cpp src/paint_tools.cpp src/guide.cpp src/conv.cpp src/raster.cpp src/material.cpp src/atlas.cpp src/icon_validation.cpp src/icon_sheet.cpp src/toolbar_strip.cpp src/icon_export.cpp src/asset_browser.cpp src/file_change.cpp src/file_reveal.cpp src/alpha_tools.cpp src/icon_effects.cpp src/numeric_transform.cpp src/icon_palette.cpp src/icon_palette_file.cpp src/icon_generation.cpp src/icon_states.cpp src/icon_batch.cpp src/icon_stamp.cpp src/document.cpp src/document_atlas.cpp src/curve.cpp src/document_curve.cpp src/document_path.cpp src/superimpose.cpp src/file_type.cpp src/command_line.cpp src/codecs.cpp src/icon_codec.cpp src/import_codecs.cpp src/warp.cpp src/canvas_surface.cpp)
target_sources(paint_core PRIVATE src/geometry_style.cpp src/geometry_organic.cpp src/geometry_markers.cpp)
target_include_directories(paint_core PUBLIC src PRIVATE vendor/playsuite-paper vendor/stb ${WEBP_INCLUDE_DIR})
if(MSVC)
  set_source_files_properties(vendor/playsuite-paper/paper.cpp PROPERTIES COMPILE_OPTIONS "/fp:precise")
else()
  set_source_files_properties(vendor/playsuite-paper/paper.cpp PROPERTIES COMPILE_OPTIONS "-ffp-contract=off;-fno-fast-math")
endif()
target_link_libraries(paint_core PUBLIC ${RAINSTAR_TIFF_TARGET} ${RAINSTAR_WEBP_TARGET} avif)
# SVG import (src/import_codecs.cpp) reads, inspects and rewrites the source
# with stxlib::xml (stxlib::algorithms, linked below), in place of TinyXML-2,
# and draws it with GUI.Forms' VectorDrawing (stx_svg), in place of LunaSVG;
# the frontend-free build has no SVG import.
# CONV resampling, the transform tools and the rotated canvas view
# (src/conv.cpp, src/warp.cpp, src/canvas_surface.cpp) use stxlib::conv (in
# stxlib::algorithms). stx_conv, the CONV library these replaced, is retired
# with its one-off comparison (deprecated_code entry J10).
# Both ship beside GUI.Forms:
# cmake/GUIFormsFrontend.cmake links them once the toolkit or SDK has found
# them. Without the GUI.Forms frontend they must be found on CMAKE_PREFIX_PATH.
# The canvas text tool draws with Portsmouth, which GUI.Forms ships in its
# font pack: the GUI.Forms frontend takes the faces from it
# (gui_forms::bundled_face_bytes, src/text.cpp), so the program carries no
# second copy. Only a build without the frontend, or the retired SDL one,
# whose ImGui reads the regular face, embeds its own (scripts/embed-fonts.py).
if(NOT RAINSTAR_GUI_FORMS OR RAINSTAR_LEGACY_UI)
  target_sources(paint_core PRIVATE src/embedded_font.cpp)
endif()
if(NOT RAINSTAR_GUI_FORMS)
  find_package(stxlib CONFIG REQUIRED)
  target_link_libraries(paint_core PUBLIC stxlib::algorithms)
endif()
if(WIN32)
  # command_line.cpp reads the UTF-16 command line with CommandLineToArgvW.
  target_link_libraries(paint_core PRIVATE shell32)
endif()
if(APPLE)
  target_link_libraries(paint_core PUBLIC "-framework ImageIO" "-framework CoreGraphics" "-framework CoreFoundation")
endif()
if(RAINSTAR_LEGACY_UI)
  add_library(imgui STATIC vendor/imgui/imgui.cpp vendor/imgui/imgui_draw.cpp vendor/imgui/imgui_tables.cpp vendor/imgui/imgui_widgets.cpp vendor/imgui/backends/imgui_impl_sdl3.cpp vendor/imgui/backends/imgui_impl_sdlrenderer3.cpp)
  target_include_directories(imgui PUBLIC vendor/imgui vendor/imgui/backends)
  target_link_libraries(imgui PUBLIC SDL3::SDL3)
  add_executable(plan-paint-legacy MACOSX_BUNDLE src/main.cpp src/application.cpp src/curve_editor.cpp src/atlas_ui.cpp src/renderer.cpp src/idle_render.cpp src/ribbon.cpp src/help.cpp src/platform.cpp src/color_editor.cpp src/text_canvas.cpp src/reshape.cpp src/rotation.cpp)
  target_link_libraries(plan-paint-legacy PRIVATE paint_core imgui)
  target_include_directories(plan-paint-legacy PRIVATE vendor/stb)
  if(WIN32)
    target_sources(plan-paint-legacy PRIVATE packaging/windows.rc)
    target_include_directories(plan-paint-legacy PRIVATE assets)
    set_target_properties(plan-paint-legacy PROPERTIES WIN32_EXECUTABLE TRUE)
  endif()
  set_target_properties(plan-paint-legacy PROPERTIES MACOSX_BUNDLE_BUNDLE_NAME "Plan Paint" MACOSX_BUNDLE_GUI_IDENTIFIER "com.malkuthsoft.planpaint.legacy" MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}" MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
  if(APPLE)
    target_sources(plan-paint-legacy PRIVATE assets/app-icon.icns)
    set_source_files_properties(assets/app-icon.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(plan-paint-legacy PROPERTIES MACOSX_BUNDLE_ICON_FILE app-icon.icns)
    enable_language(OBJCXX)
    target_sources(plan-paint-legacy PRIVATE src/platform_mac.mm)
    target_link_libraries(plan-paint-legacy PRIVATE "-framework Cocoa" "-framework UniformTypeIdentifiers")
  endif()
endif()
if(MSVC)
  add_compile_options(/utf-8)
  target_compile_options(paint_core PRIVATE /W4 /permissive- /utf-8)
  if(RAINSTAR_LEGACY_UI)
      target_compile_options(plan-paint-legacy PRIVATE /utf-8)
  endif()
else()
  target_compile_options(paint_core PRIVATE -Wall -Wextra -Wpedantic)
  if(RAINSTAR_LEGACY_UI)
      target_compile_options(plan-paint-legacy PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()
enable_testing()
add_executable(paint-icon-batch-tests tests/icon_batch_tests.cpp)
target_link_libraries(paint-icon-batch-tests PRIVATE paint_core)
add_test(NAME paint-icon-batch COMMAND paint-icon-batch-tests)
# Languages come from GUI.Forms' locale system (src/localization.cpp); a build
# without the frontend shows English only, so the packs are tested with it.
if(RAINSTAR_GUI_FORMS)
  add_executable(paint-localization-tests tests/localization_tests.cpp)
  target_link_libraries(paint-localization-tests PRIVATE paint_core)
  add_test(NAME paint-localization COMMAND paint-localization-tests "${CMAKE_CURRENT_SOURCE_DIR}/languages")
endif()
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  # Every message the source declares (tr("name", "English"), and the values
  # in src/declared_messages.inc) is in the source pack with its English, and
  # every pack's terms name declared messages with the same placeholders, and
  # every value declaration's English still appears in the source or a form:
  # GUI.Forms' tools/message_packs.py check at the resolved GUI.Forms commit.
  # The tool is standard-library Python and reads only Plan Paint's sources,
  # forms and packs, so any copy at that commit serves: the browser build's
  # source checkout; else the SDK's share/GUIForms/tools/, where an SDK that
  # installs it carries it (1604fb1e5's install rules do not); else the
  # tools-only checkout at gui_forms/tools/ that build.yml makes at the
  # resolved commit. PAINT_MESSAGE_PACKS_TOOL names another.
  set(paint_message_packs_candidates
    "${CMAKE_CURRENT_SOURCE_DIR}/.sdk/gui-forms-sdk/share/GUIForms/tools/message_packs.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/gui_forms/tools/message_packs.py")
  if(RAINSTAR_TOOLKIT_SOURCE_DIR)
    list(PREPEND paint_message_packs_candidates "${RAINSTAR_TOOLKIT_SOURCE_DIR}/tools/message_packs.py")
  endif()
  set(paint_message_packs_default "")
  foreach(candidate IN LISTS paint_message_packs_candidates)
    if(EXISTS "${candidate}")
      set(paint_message_packs_default "${candidate}")
      break()
    endif()
  endforeach()
  set(PAINT_MESSAGE_PACKS_TOOL "${paint_message_packs_default}" CACHE FILEPATH
      "GUI.Forms' tools/message_packs.py at the resolved commit, for paint-language-catalogs")
  if(NOT PAINT_MESSAGE_PACKS_TOOL)
    message(STATUS "No GUI.Forms tools/message_packs.py at the resolved commit: paint-language-catalogs is not added")
  else()
    add_test(NAME paint-language-catalogs COMMAND "${Python3_EXECUTABLE}" -B
      "${PAINT_MESSAGE_PACKS_TOOL}" check
      --source "${CMAKE_CURRENT_SOURCE_DIR}/src" --declarations "${CMAKE_CURRENT_SOURCE_DIR}/src/declared_messages.inc"
      --value-file "${CMAKE_CURRENT_SOURCE_DIR}/forms/about.form" --value-file "${CMAKE_CURRENT_SOURCE_DIR}/forms/english_help.form"
      --value-file "${CMAKE_CURRENT_SOURCE_DIR}/forms/tool_size.form"
      --packs "${CMAKE_CURRENT_SOURCE_DIR}/languages" --built-in en-us --base "${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
  add_test(NAME paint-publication COMMAND "${Python3_EXECUTABLE}" -m unittest discover
    -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p test_publication.py)
endif()
add_executable(paint-recovery-tests tests/recovery_tests.cpp)
target_link_libraries(paint-recovery-tests PRIVATE paint_core)
add_test(NAME paint-recovery COMMAND paint-recovery-tests)
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  add_test(NAME paint-recovery-process COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/recovery_process.py" "$<TARGET_FILE:paint-recovery-tests>")
endif()
add_executable(paint-gradient-tests tests/gradient_tests.cpp)
target_link_libraries(paint-gradient-tests PRIVATE paint_core)
add_test(NAME paint-gradient COMMAND paint-gradient-tests)
add_executable(paint-dither-tests tests/dither_tests.cpp)
target_link_libraries(paint-dither-tests PRIVATE paint_core)
add_test(NAME paint-dither COMMAND paint-dither-tests)
# The canvas on its growable block: re-stride against reset and
# composite, and the tile history against whole snapshots.
add_executable(paint-canvas-history-tests tests/canvas_history_tests.cpp)
target_link_libraries(paint-canvas-history-tests PRIVATE paint_core)
add_test(NAME paint-canvas-history COMMAND paint-canvas-history-tests)
add_executable(paint-tests tests/core_tests.cpp)
target_link_libraries(paint-tests PRIVATE paint_core)
add_test(NAME paint-core COMMAND paint-tests)
add_executable(paint-carpet-tests tests/carpet_tests.cpp)
target_link_libraries(paint-carpet-tests PRIVATE paint_core)
add_test(NAME paint-carpet COMMAND paint-carpet-tests)
add_executable(paint-sticky-note-tests tests/sticky_note_tests.cpp)
target_link_libraries(paint-sticky-note-tests PRIVATE paint_core)
add_test(NAME paint-sticky-note COMMAND paint-sticky-note-tests)
add_executable(paint-spirograph-tests tests/spirograph_tests.cpp)
target_link_libraries(paint-spirograph-tests PRIVATE paint_core)
add_test(NAME paint-spirograph COMMAND paint-spirograph-tests)
# The pixel scratch against the hash-map strokes it replaced, pixel for pixel.
add_executable(paint-pixel-scratch-tests tests/pixel_scratch_tests.cpp)
target_link_libraries(paint-pixel-scratch-tests PRIVATE paint_core)
add_test(NAME paint-pixel-scratch COMMAND paint-pixel-scratch-tests)
if(RAINSTAR_LEGACY_UI)
    install(TARGETS plan-paint-legacy BUNDLE DESTINATION . RUNTIME DESTINATION .)
endif()
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION .)

if(RAINSTAR_LEGACY_UI)
  add_executable(paint-ui-tests tests/ui_tests.cpp src/application.cpp src/curve_editor.cpp src/atlas_ui.cpp src/renderer.cpp src/idle_render.cpp src/ribbon.cpp src/help.cpp src/platform.cpp src/color_editor.cpp src/text_canvas.cpp src/reshape.cpp src/rotation.cpp)
  target_include_directories(paint-ui-tests PRIVATE vendor/stb)
  target_link_libraries(paint-ui-tests PRIVATE paint_core imgui)
  if(APPLE)
    target_sources(paint-ui-tests PRIVATE src/platform_mac.mm)
    target_link_libraries(paint-ui-tests PRIVATE "-framework Cocoa" "-framework UniformTypeIdentifiers")
  endif()
  add_test(NAME paint-interactions COMMAND paint-ui-tests)
endif()
add_executable(paint-warp-tests tests/warp_tests.cpp)
target_link_libraries(paint-warp-tests PRIVATE paint_core)
add_test(NAME paint-warp COMMAND paint-warp-tests)
add_executable(paint-canvas-surface-tests tests/canvas_surface_tests.cpp)
target_link_libraries(paint-canvas-surface-tests PRIVATE paint_core)
add_test(NAME paint-canvas-surface COMMAND paint-canvas-surface-tests)
add_executable(paint-smoothing-tests tests/smoothing_tests.cpp)
target_link_libraries(paint-smoothing-tests PRIVATE paint_core)
add_test(NAME paint-smoothing COMMAND paint-smoothing-tests)
add_executable(paint-geometry-style-tests tests/geometry_style_tests.cpp)
target_link_libraries(paint-geometry-style-tests PRIVATE paint_core)
add_test(NAME paint-geometry-style COMMAND paint-geometry-style-tests)

if(RAINSTAR_LEGACY_UI)
  if(WIN32)
    foreach(application plan-paint-legacy paint-ui-tests)
      target_sources(${application} PRIVATE src/print_windows.cpp src/desktop_windows.cpp)
      target_link_libraries(${application} PRIVATE comdlg32 gdi32 ole32 oleaut32 uuid)
    endforeach()
  elseif(UNIX AND NOT APPLE)
    pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
    foreach(application plan-paint-legacy paint-ui-tests)
      target_sources(${application} PRIVATE src/print_linux.cpp src/desktop_linux.cpp)
      target_link_libraries(${application} PRIVATE PkgConfig::GTK3)
    endforeach()
  endif()

endif()

if(RAINSTAR_GUI_FORMS)
  include(cmake/GUIFormsFrontend.cmake)
endif()

option(RAINSTAR_BENCHMARKS "Build standalone timing and checksum harnesses" OFF)
if(RAINSTAR_BENCHMARKS)
  add_executable(paint-benchmark benchmarks/conv_benchmark.cpp)
  target_link_libraries(paint-benchmark PRIVATE paint_core)
  add_executable(paint-carpet-benchmark benchmarks/carpet_benchmark.cpp)
  target_link_libraries(paint-carpet-benchmark PRIVATE paint_core)
  # ns per pointer move before and after the pixel scratch (run by hand).
  add_executable(paint-pixel-scratch-benchmark benchmarks/pixel_scratch_benchmark.cpp)
  target_include_directories(paint-pixel-scratch-benchmark PRIVATE tests)
  target_link_libraries(paint-pixel-scratch-benchmark PRIVATE paint_core)
endif()

option(RAINSTAR_COMPILER_REPORTS "Save CONV assembly and vectorization diagnostics" OFF)
if(RAINSTAR_COMPILER_REPORTS)
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/compiler-reports")
  foreach(kernel conv warp)
    if(MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      set_property(SOURCE src/${kernel}.cpp APPEND PROPERTY COMPILE_OPTIONS
        /FAs "/Fa${CMAKE_CURRENT_BINARY_DIR}/compiler-reports/${kernel}.asm"
        "/clang:-Rpass=loop-vectorize|slp-vectorizer")
    elseif(MSVC)
      set_property(SOURCE src/${kernel}.cpp APPEND PROPERTY COMPILE_OPTIONS
        /FAs "/Fa${CMAKE_CURRENT_BINARY_DIR}/compiler-reports/${kernel}.asm")
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
      set_property(SOURCE src/${kernel}.cpp APPEND PROPERTY COMPILE_OPTIONS
        -save-temps=obj "-fopt-info-vec-all=${CMAKE_CURRENT_BINARY_DIR}/compiler-reports/${kernel}.txt")
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      set_property(SOURCE src/${kernel}.cpp APPEND PROPERTY COMPILE_OPTIONS
        -save-temps=obj "-Rpass=loop-vectorize|slp-vectorizer")
    endif()
  endforeach()
endif()

add_executable(paint-format-tests tests/format_tests.cpp)
target_link_libraries(paint-format-tests PRIVATE paint_core)
target_compile_definitions(paint-format-tests PRIVATE FORMAT_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/formats")
add_test(NAME paint-formats COMMAND paint-format-tests)
add_executable(paint-file-open-tests tests/file_open_tests.cpp)
target_link_libraries(paint-file-open-tests PRIVATE paint_core)
add_test(NAME paint-file-open COMMAND paint-file-open-tests)
add_executable(paint-icon-states-tests tests/icon_states_tests.cpp)
target_link_libraries(paint-icon-states-tests PRIVATE paint_core)
add_test(NAME paint-icon-states COMMAND paint-icon-states-tests)
add_executable(paint-icon-palette-tests tests/icon_palette_tests.cpp)
target_link_libraries(paint-icon-palette-tests PRIVATE paint_core)
add_test(NAME paint-icon-palette COMMAND paint-icon-palette-tests)
add_executable(paint-icon-export-tests tests/icon_export_tests.cpp)
target_link_libraries(paint-icon-export-tests PRIVATE paint_core)
add_test(NAME paint-icon-export COMMAND paint-icon-export-tests)

add_executable(paint-codec-security-tests tests/codec_security_tests.cpp)
target_link_libraries(paint-codec-security-tests PRIVATE paint_core)
target_compile_definitions(paint-codec-security-tests PRIVATE FORMAT_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/formats")
add_test(NAME paint-codec-security COMMAND paint-codec-security-tests)

add_executable(paint-asset-browser-tests tests/asset_browser_tests.cpp)
target_link_libraries(paint-asset-browser-tests PRIVATE paint_core)
add_test(NAME paint-asset-browser COMMAND paint-asset-browser-tests)

add_executable(paint-alpha-tools-tests tests/alpha_tools_tests.cpp)
target_link_libraries(paint-alpha-tools-tests PRIVATE paint_core)
add_test(NAME paint-alpha-tools COMMAND paint-alpha-tools-tests)
add_executable(paint-icon-effects-tests tests/icon_effects_tests.cpp)
target_link_libraries(paint-icon-effects-tests PRIVATE paint_core)
add_test(NAME paint-icon-effects COMMAND paint-icon-effects-tests)
add_executable(paint-icon-validation-tests tests/icon_validation_tests.cpp)
target_link_libraries(paint-icon-validation-tests PRIVATE paint_core)
add_test(NAME paint-icon-validation COMMAND paint-icon-validation-tests)
add_executable(paint-toolbar-strip-tests tests/toolbar_strip_tests.cpp)
target_link_libraries(paint-toolbar-strip-tests PRIVATE paint_core)
add_test(NAME paint-toolbar-strip COMMAND paint-toolbar-strip-tests)
add_executable(paint-numeric-transform-tests tests/numeric_transform_tests.cpp)
target_link_libraries(paint-numeric-transform-tests PRIVATE paint_core)
add_test(NAME paint-numeric-transform COMMAND paint-numeric-transform-tests)

# Release builds discard unreachable code and fold first-party code across object
# boundaries. Keep numerical semantics intact: no fast-math flags are enabled.
include(CheckIPOSupported)
check_ipo_supported(RESULT RAINSTAR_IPO_SUPPORTED OUTPUT RAINSTAR_IPO_ERROR)
# Tests consume the same IPO archives and must enable the matching linker mode.
get_property(paint_build_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
set(paint_check_targets)
foreach(target IN LISTS paint_build_targets)
  if(target MATCHES "^paint-.*tests$" OR target STREQUAL "paint-tests")
    list(APPEND paint_check_targets ${target})
  endif()
endforeach()
set(paint_optimized_targets paint_core ${paint_check_targets})
if(RAINSTAR_GUI_FORMS)
  list(APPEND paint_optimized_targets paint_forms plan-paint)
endif()
if(RAINSTAR_LEGACY_UI)
  list(APPEND paint_optimized_targets plan-paint-legacy)
endif()
foreach(target IN LISTS paint_optimized_targets)
  if(RAINSTAR_IPO_SUPPORTED)
    set_target_properties(${target} PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE
      INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL TRUE)
  endif()
  if(NOT MSVC AND NOT APPLE)
    target_compile_options(${target} PRIVATE "$<$<CONFIG:Release,MinSizeRel>:-ffunction-sections;-fdata-sections>")
  endif()
endforeach()

# The native recipe and local developers use the same build/check/package targets.
if(Python3_Interpreter_FOUND)
  add_custom_target(check
    COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure --timeout 180
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/check-style.py"
    DEPENDS ${paint_check_targets}
    USES_TERMINAL)
endif()
foreach(target IN ITEMS plan-paint-legacy plan-paint)
  if(TARGET ${target})
    if(APPLE)
      target_link_options(${target} PRIVATE "$<$<CONFIG:Release,MinSizeRel>:-Wl,-dead_strip>")
    elseif(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
      # lld-link (clang for x86_64-pc-windows-msvc) takes the MSVC spellings.
      target_link_options(${target} PRIVATE "$<$<CONFIG:Release,MinSizeRel>:LINKER:/OPT:REF>"
        "$<$<CONFIG:Release,MinSizeRel>:LINKER:/OPT:ICF>")
    else()
      target_link_options(${target} PRIVATE "$<$<CONFIG:Release,MinSizeRel>:-Wl,--gc-sections>")
    endif()
  endif()
endforeach()
# The build guard runs once every target exists, and again before every build.
if(PAINT_DEVKIT_SDK)
  gui_forms_devkit_build_guard()
endif()
