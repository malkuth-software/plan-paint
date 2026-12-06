# The browser copy's language index (src/localization.cpp,
# read_language_index): one line a translation, its tag, name and direction
# separated by tabs, read from each file's @language, @name and @direction.
# The page's pack carries the index alone; a translation is fetched from the
# site when it is chosen (fetch_language_file).
#   cmake -DOUTPUT=<languages.index> -DFILES=<file|file|...> -P write_language_index.cmake
# A file without the three entries, or whose @language is not its file
# name, fails the build.
cmake_minimum_required(VERSION 3.25)
string(REPLACE "|" ";" FILES "${FILES}")
set(content "")
foreach(file IN LISTS FILES)
    file(READ "${file}" text)
    get_filename_component(stem "${file}" NAME_WE)
    foreach(key IN ITEMS language name direction)
        if(NOT text MATCHES "\"@${key}\"[ \t\r\n]*:[ \t\r\n]*\"([^\"\\\\\t\r\n]*)\"")
            message(FATAL_ERROR "${file} has no @${key}")
        endif()
        set(${key} "${CMAKE_MATCH_1}")
    endforeach()
    if(NOT language STREQUAL stem)
        message(FATAL_ERROR "${file} names the language ${language}, not ${stem}")
    endif()
    string(APPEND content "${language}\t${name}\t${direction}\n")
endforeach()
if(EXISTS "${OUTPUT}")
    file(READ "${OUTPUT}" existing)
    if(existing STREQUAL content)
        return()
    endif()
endif()
file(WRITE "${OUTPUT}" "${content}")
