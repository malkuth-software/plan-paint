#include "localization.hpp"
#include "paths.hpp"
#include "safe_file.hpp"
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <vector>
#if defined(__EMSCRIPTEN__)
#include <gui_forms/platform/page_files.hpp>
#endif
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif
// The host OS's preferred languages are read by GUI.Forms' surface
// (gui_forms::Application::host_locale, src/localization.cpp); what stays here
// is where Plan Paint keeps its packs and how the browser copy fetches one.
namespace paint {
LanguageFetch fetch_language_file(const LanguageInfo& pack) {
#if defined(__EMSCRIPTEN__)
    // The page's pack holds only the index (cmake/GUIFormsFrontend.cmake):
    // the chosen translation is asked of the site's languages/ folder before
    // the first window, which is built in it, and kept in the program's file
    // system for the run. The program waits for the arrival, not on a fetch:
    // the page fetches and retries on its own timers meanwhile. A file that
    // has not arrived in 10 s leaves the built-in English for this run.
    const gui_forms::PageFileAnswer answer = gui_forms::await_page_file(language_page_path(pack), std::chrono::seconds(10));
    if (answer.status != gui_forms::PageFileStatus::arrived) { return LanguageFetch::failed; }
    return keep_language_file(pack, answer.bytes) ? LanguageFetch::fetched : LanguageFetch::failed;
#else
    static_cast<void>(pack);
    return LanguageFetch::none;
#endif
}
std::string language_page_path(const LanguageInfo& pack) {
    return "languages/" + path_to_utf8(pack.file.filename());
}
bool keep_language_file(const LanguageInfo& pack, const std::vector<std::byte>& bytes) {
    std::vector<std::uint8_t> copy(bytes.size());
    for (std::size_t index = 0; index < bytes.size(); ++index) { copy[index] = static_cast<std::uint8_t>(bytes[index]); }
    try {
        write_file_atomic(copy, path_to_utf8(pack.file), "Cannot keep the language pack.");
    } catch (const std::exception&) { return false; }
    return true;
}
std::filesystem::path application_language_directory() {
#if defined(__EMSCRIPTEN__)
    // The browser has no executable file: the page's asset pack places the
    // translations here (cmake/GUIFormsFrontend.cmake, the web site).
    // std-rules: allow(filesystem) a constant path value, built as the other hosts' branches build theirs
    const std::filesystem::path directory("/paint/languages");
    return directory;
#else
    // The executable's path, of the type this function returns: empty until a host
    // branch below finds it (each builds it as paths.hpp does).
    decltype(application_language_directory()) executable;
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
    if (size > 0 && size < path.size()) { executable = std::wstring(path.data(), size); }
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
