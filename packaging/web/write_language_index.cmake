# The browser copy's language index (GUI.Forms discover_message_packs, which
# src/localization.cpp calls): one line a translation, its tag, name and
# direction separated by tabs, read from each locales-<tag>.xml's <locale>
# element (xml:lang, name, direction; "ltr" when absent). The page's pack
# carries the index alone; a translation is fetched from the site when it is
# chosen (fetch_language_file).
#   cmake -DOUTPUT=<languages.index> -DFILES=<file|file|...> -P write_language_index.cmake
# A file without xml:lang and name, or whose xml:lang is not its file name,
# fails the build.
cmake_minimum_required(VERSION 3.25)
string(REPLACE "|" ";" FILES "${FILES}")
set(content "")
foreach(file IN LISTS FILES)
    file(READ "${file}" text)
    if(NOT text MATCHES "<locale[ \t\r\n]([^>]*)>")
        message(FATAL_ERROR "${file} has no <locale> element")
    endif()
    set(attributes " ${CMAKE_MATCH_1}")
    get_filename_component(file_name "${file}" NAME)
    string(REGEX REPLACE "^locales-(.*)\\.xml$" "\\1" stem "${file_name}")
    set(direction "ltr")
    foreach(key IN ITEMS xml:lang name direction)
        if(attributes MATCHES "[ \t\r\n]${key}=\"([^\"\t\r\n]*)\"")
            set(value "${CMAKE_MATCH_1}")
            # The five entities the locale XML allows in a name.
            string(REPLACE "&lt;" "<" value "${value}")
            string(REPLACE "&gt;" ">" value "${value}")
            string(REPLACE "&quot;" "\"" value "${value}")
            string(REPLACE "&apos;" "'" value "${value}")
            string(REPLACE "&amp;" "&" value "${value}")
            if(key STREQUAL "xml:lang")
                set(language "${value}")
            else()
                set(${key} "${value}")
            endif()
        elseif(NOT key STREQUAL "direction")
            message(FATAL_ERROR "${file} has no ${key}")
        endif()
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
