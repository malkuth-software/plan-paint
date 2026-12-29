# Makes a built macOS application bundle self-contained: the shared LLVM C++
# runtime (libc++, libc++abi and libunwind) that the harness toolchain links
# through an absolute rpath into its LLVM tree (template_harness
# harness/cmake/llvm.cmake, while HARNESS_STATIC_CXX_RUNTIME is OFF) is
# copied into Contents/Frameworks, the program's absolute rpaths are replaced
# by @executable_path/../Frameworks, the published bundle's Info.plist keys
# are set, and the bundle is signed ad hoc again. With a static runtime only
# the keys and the signature change.
#
# Included from CMakeLists: paint_bundle_macos_runtime(<target>) adds the step
# as <target>-bundle, run on every build after <target>. Run as a script
# (cmake -DPAINT_BUNDLE_EXECUTABLE=<path> -P BundleMacRuntime.cmake) it does
# the work on one bundled executable.

if(NOT CMAKE_SCRIPT_MODE_FILE)
  set(PAINT_BUNDLE_MACOS_RUNTIME_SCRIPT "${CMAKE_CURRENT_LIST_FILE}")
  function(paint_bundle_macos_runtime target)
    if(NOT APPLE)
      return()
    endif()
    # A macOS build on the Linux build host (STXlib's cmake/macos-from-linux.cmake,
    # owner ruling 2026-12-23) links the C++ runtime statically and has neither
    # plutil nor codesign: scripts/package-macos.py, run on the Mac that
    # packages the tree, sets the keys and signs.
    if(NOT CMAKE_HOST_APPLE)
      return()
    endif()
    # A target of its own that runs on every build, after the program and
    # its resources: a resource copied without a relink breaks the seal too.
    add_custom_target(${target}-bundle ALL
      COMMAND "${CMAKE_COMMAND}" "-DPAINT_BUNDLE_EXECUTABLE=$<TARGET_FILE:${target}>"
              -P "${PAINT_BUNDLE_MACOS_RUNTIME_SCRIPT}"
      COMMENT "Bundling the C++ runtime into ${target}.app and signing it"
      VERBATIM)
    add_dependencies(${target}-bundle ${target})
  endfunction()
  return()
endif()

if(NOT PAINT_BUNDLE_EXECUTABLE OR NOT EXISTS "${PAINT_BUNDLE_EXECUTABLE}")
  message(FATAL_ERROR "PAINT_BUNDLE_EXECUTABLE names no built executable: '${PAINT_BUNDLE_EXECUTABLE}'")
endif()
get_filename_component(macos_directory "${PAINT_BUNDLE_EXECUTABLE}" DIRECTORY)
get_filename_component(contents_directory "${macos_directory}" DIRECTORY)
set(frameworks "${contents_directory}/Frameworks")
get_filename_component(app_directory "${contents_directory}" DIRECTORY)
set(bundle_rpath "@executable_path/../Frameworks")
set(runtime_name_pattern "^lib(c\\+\\+|c\\+\\+abi|unwind)(\\.[0-9]+)*\\.dylib$")

function(run_tool output_variable)
  execute_process(COMMAND ${ARGN} OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE result)
  if(NOT result EQUAL 0)
    list(JOIN ARGN " " command)
    message(FATAL_ERROR "${command} failed (${result}): ${error}")
  endif()
  set(${output_variable} "${output}" PARENT_SCOPE)
endfunction()

# The LC_RPATH entries of `binary`, in load-command order.
function(read_rpaths binary output_variable)
  run_tool(listing otool -l "${binary}")
  string(REGEX MATCHALL "cmd LC_RPATH\n[^\n]*\n[ ]*path [^\n]* \\(offset" entries "${listing}")
  set(paths)
  foreach(entry IN LISTS entries)
    string(REGEX REPLACE ".*path (.*) \\(offset$" "\\1" path "${entry}")
    list(APPEND paths "${path}")
  endforeach()
  set(${output_variable} "${paths}" PARENT_SCOPE)
endfunction()

# The install names `binary` imports, without its own id.
function(read_imports binary output_variable)
  run_tool(identifier otool -D "${binary}")
  string(REGEX REPLACE "^[^\n]*\n?" "" identifier "${identifier}")
  string(STRIP "${identifier}" identifier)
  run_tool(listing otool -L "${binary}")
  string(REGEX MATCHALL "\n[\t ]+[^\n]* \\(compatibility version" lines "${listing}")
  set(names)
  foreach(line IN LISTS lines)
    string(REGEX REPLACE "^\n[\t ]+(.*) \\(compatibility version$" "\\1" name "${line}")
    if(NOT name STREQUAL identifier)
      list(APPEND names "${name}")
    endif()
  endforeach()
  set(${output_variable} "${names}" PARENT_SCOPE)
endfunction()

read_rpaths("${PAINT_BUNDLE_EXECUTABLE}" executable_rpaths)
set(search_directories)
foreach(path IN LISTS executable_rpaths)
  if(IS_ABSOLUTE "${path}")
    list(APPEND search_directories "${path}")
  endif()
endforeach()
file(MAKE_DIRECTORY "${frameworks}")

# Copies the runtime closure: each @rpath import named like the C++ runtime
# comes from an absolute rpath directory of the program (or is already in
# Frameworks from an earlier link), under the name it is imported by.
set(pending "${PAINT_BUNDLE_EXECUTABLE}")
set(visited)
set(bundled)
while(pending)
  list(POP_FRONT pending binary)
  if(binary IN_LIST visited)
    continue()
  endif()
  list(APPEND visited "${binary}")
  read_imports("${binary}" imports)
  foreach(name IN LISTS imports)
    if(name MATCHES "^/System/" OR name MATCHES "^/usr/lib/")
      continue()
    endif()
    get_filename_component(leaf "${name}" NAME)
    if(NOT leaf MATCHES "${runtime_name_pattern}")
      message(FATAL_ERROR "${binary} imports ${name}, which is neither a system library nor the C++ runtime")
    endif()
    set(source "")
    if(IS_ABSOLUTE "${name}" AND EXISTS "${name}")
      set(source "${name}")
    else()
      foreach(directory IN LISTS search_directories)
        if(EXISTS "${directory}/${leaf}")
          set(source "${directory}/${leaf}")
          break()
        endif()
      endforeach()
    endif()
    set(destination "${frameworks}/${leaf}")
    if(source)
      file(REAL_PATH "${source}" source)
      file(COPY_FILE "${source}" "${destination}" ONLY_IF_DIFFERENT)
      file(CHMOD "${destination}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    elseif(NOT EXISTS "${destination}")
      message(FATAL_ERROR "${binary} imports ${name}, found in no rpath directory: ${search_directories}")
    endif()
    if(NOT name STREQUAL "@rpath/${leaf}")
      run_tool(ignored install_name_tool -change "${name}" "@rpath/${leaf}" "${binary}")
    endif()
    list(APPEND bundled "${leaf}")
    list(APPEND pending "${destination}")
  endforeach()
endwhile()
list(REMOVE_DUPLICATES bundled)

# Each bundled library names itself by @rpath and finds its siblings beside it.
foreach(leaf IN LISTS bundled)
  set(library "${frameworks}/${leaf}")
  run_tool(ignored install_name_tool -id "@rpath/${leaf}" "${library}")
  read_rpaths("${library}" library_rpaths)
  foreach(path IN LISTS library_rpaths)
    if(IS_ABSOLUTE "${path}")
      run_tool(ignored install_name_tool -delete_rpath "${path}" "${library}")
    endif()
  endforeach()
  if(NOT "@loader_path" IN_LIST library_rpaths)
    run_tool(ignored install_name_tool -add_rpath "@loader_path" "${library}")
  endif()
endforeach()

# The program: no absolute rpath, only its Frameworks folder.
foreach(path IN LISTS executable_rpaths)
  if(IS_ABSOLUTE "${path}")
    run_tool(ignored install_name_tool -delete_rpath "${path}" "${PAINT_BUNDLE_EXECUTABLE}")
  endif()
endforeach()
if(NOT bundle_rpath IN_LIST executable_rpaths)
  run_tool(ignored install_name_tool -add_rpath "${bundle_rpath}" "${PAINT_BUNDLE_EXECUTABLE}")
endif()

# The keys the published bundle carries (scripts/package-macos.py, 1.2): the
# deployment target the toolchain links for, and Plan Paint as an image editor.
set(info_plist "${contents_directory}/Info.plist")
run_tool(ignored plutil -replace LSMinimumSystemVersion -string 14.0 "${info_plist}")
run_tool(ignored plutil -replace CFBundleDocumentTypes -json
  "[{\"CFBundleTypeName\":\"Image\",\"CFBundleTypeRole\":\"Editor\",\"LSHandlerRank\":\"Alternate\",\"LSItemContentTypes\":[\"public.image\"]}]"
  "${info_plist}")

# install_name_tool invalidates the linker's ad hoc signature: sign the
# libraries, then the bundle that seals them.
foreach(leaf IN LISTS bundled)
  run_tool(ignored codesign --force --sign - "${frameworks}/${leaf}")
endforeach()
run_tool(ignored codesign --force --sign - "${app_directory}")
run_tool(ignored codesign --verify --strict "${app_directory}")
