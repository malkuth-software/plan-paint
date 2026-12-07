#include "localization.hpp"
#include "paths.hpp"
#include "safe_file.hpp"
#include <chrono>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <system_error>
#include <vector>
#if defined(__EMSCRIPTEN__)
#include <gui_forms/platform/page_files.hpp>
#endif
#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <mach-o/dyld.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif
namespace paint {
namespace {
void append_language_list(std::vector<std::string>& output, const char* list) {
    if (!list) { return; }
    const std::string text(list);
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = text.find(':', start);
        const std::string normalized = normalize_language_tag(text.substr(start, end == std::string::npos ? end : end - start));
        if (!normalized.empty()) { output.push_back(normalized); }
        if (end == std::string::npos) { break; }
        start = end + 1;
    }
}
} // namespace
std::vector<std::string> system_languages() {
    std::vector<std::string> result;
#if defined(__APPLE__)
    CFArrayRef preferred = CFLocaleCopyPreferredLanguages();
    if (preferred) {
        const CFIndex count = CFArrayGetCount(preferred);
        for (CFIndex i = 0; i < count && i < 128; ++i) {
            CFStringRef language = static_cast<CFStringRef>(CFArrayGetValueAtIndex(preferred, i));
            char name[256] = {};
            if (language && CFGetTypeID(language) == CFStringGetTypeID() &&
                CFStringGetCString(language, name, sizeof(name), kCFStringEncodingUTF8)) {
                append_language_list(result, name);
            }
        }
        CFRelease(preferred);
    }
#elif defined(_WIN32)
    ULONG count = 0, size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) && size > 0 && size < 65536) {
        std::vector<wchar_t> names(size);
        if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, names.data(), &size)) {
            std::size_t index = 0;
            while (index < names.size() && names[index]) {
                std::string name;
                while (index < names.size() && names[index]) { name.push_back(static_cast<char>(names[index++])); }
                append_language_list(result, name.c_str());
                ++index;
            }
        }
    }
    if (result.empty()) {
        wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
        if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH)) {
            const std::wstring wide(name);
            const std::string narrow(wide.begin(), wide.end());
            append_language_list(result, narrow.c_str());
        }
    }
#else
    const char* locale = std::getenv("LC_ALL");
    if (!locale || !*locale) { locale = std::getenv("LC_MESSAGES"); }
    if (!locale || !*locale) { locale = std::getenv("LANG"); }
    const std::string normalized = locale ? normalize_language_tag(locale) : "";
    // GNU LANGUAGE is an ordered message-language preference unless the process
    // explicitly requests the C/POSIX locale.
    if (normalized != "en-us" || (locale && std::string_view(locale).starts_with("en"))) {
        append_language_list(result, std::getenv("LANGUAGE"));
    }
    append_language_list(result, locale);
#endif
    if (result.empty()) { result.push_back("en-us"); }
    return result;
}
bool fetch_language_file(const std::filesystem::path& file) {
#if defined(__EMSCRIPTEN__)
    // The page's pack holds only the index (cmake/GUIFormsFrontend.cmake):
    // the chosen translation is asked of the site's languages/ folder before
    // the first window, which is built in it, and kept in the program's file
    // system for the run. The program waits for the arrival, not on a fetch:
    // the page fetches and retries on its own timers meanwhile. A file that
    // has not arrived in 10 s leaves the built-in English for this run.
    std::error_code error;
    if (std::filesystem::is_regular_file(file, error)) { return true; }
    const std::string path = "languages/" + path_to_utf8(file.filename());
    const gui_forms::PageFileAnswer answer = gui_forms::await_page_file(path, std::chrono::seconds(10));
    if (answer.status != gui_forms::PageFileStatus::arrived) { return false; }
    std::vector<std::uint8_t> bytes(answer.bytes.size());
    for (std::size_t index = 0; index < answer.bytes.size(); ++index) { bytes[index] = static_cast<std::uint8_t>(answer.bytes[index]); }
    try {
        write_file_atomic(bytes, path_to_utf8(file), "Cannot keep the language pack.");
    } catch (const std::exception&) { return false; }
    return true;
#else
    static_cast<void>(file);
    return true;
#endif
}
std::filesystem::path application_language_directory() {
#if defined(__EMSCRIPTEN__)
    // The browser has no executable file: the page's asset pack places the
    // translations here (cmake/GUIFormsFrontend.cmake, the web site).
    const std::filesystem::path directory("/paint/languages");
    return directory;
#else
    std::filesystem::path executable;
#if defined(__APPLE__)
    std::uint32_t size = 0;
    static_cast<void>(_NSGetExecutablePath(nullptr, &size));
    if (size > 0 && size < 65536) {
        std::vector<char> path(size);
        if (_NSGetExecutablePath(path.data(), &size) == 0) { executable = path_from_utf8(path.data()); }
    }
#elif defined(_WIN32)
    std::vector<wchar_t> path(32768);
    const DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (size > 0 && size < path.size()) { executable = std::filesystem::path(std::wstring(path.data(), size)); }
#else
    std::vector<char> path(65536);
    const ssize_t size = readlink("/proc/self/exe", path.data(), path.size());
    if (size > 0 && static_cast<std::size_t>(size) < path.size()) {
        executable = path_from_utf8(std::string_view(path.data(), static_cast<std::size_t>(size)));
    }
#endif
    if (executable.empty()) { return {}; }
#if defined(__APPLE__)
    if (executable.parent_path().filename() == "MacOS") {
        return executable.parent_path().parent_path() / "Resources" / "languages";
    }
#endif
    return executable.parent_path() / "languages";
#endif
}
} // namespace paint
