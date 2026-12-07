// Plan Paint's languages on the GUI.Forms locale system
// (gui_forms/text/messages/messages.hpp): the toolkit reads the host OS's
// preferred languages (gui_forms::Application::host_locale), loads the packs
// and refuses a broken entry, so a user never reads a message with a hole
// where a value belongs. English is compiled in at every call site and a
// missing key, a refused pack or an absent folder cannot remove it.
//
// A build without the GUI.Forms frontend shows English only.
#include "localization.hpp"
#if defined(RAINSTAR_GUI_DRAWING)
#include <gui_forms/application/application.hpp>
#include <gui_forms/host/types/host_locale/host_locale.hpp>
#include <gui_forms/text/messages/messages.hpp>
#endif
#include <utility>
namespace paint {
namespace {
const LanguageInfo built_in_language{"en-us", "English (built in)", false, {}};
#if defined(RAINSTAR_GUI_DRAWING)
gui_forms::AvailableLanguage toolkit_language(const LanguageInfo& info) {
    return gui_forms::AvailableLanguage{info.tag, info.name,
        info.right_to_left ? gui_forms::HostTextDirection::right_to_left : gui_forms::HostTextDirection::left_to_right,
        info.file};
}
LanguageInfo paint_language(const gui_forms::AvailableLanguage& language) {
    return LanguageInfo{language.tag, language.name, language.direction == gui_forms::HostTextDirection::right_to_left,
        language.file};
}
std::vector<gui_forms::AvailableLanguage> toolkit_languages(const std::vector<LanguageInfo>& languages) {
    std::vector<gui_forms::AvailableLanguage> result;
    result.reserve(languages.size());
    for (const LanguageInfo& info : languages) { result.push_back(toolkit_language(info)); }
    return result;
}
#endif
} // namespace
struct LanguageCatalog::Messages {
#if defined(RAINSTAR_GUI_DRAWING)
    gui_forms::MessageCatalog catalog{toolkit_language(built_in_language)};
#endif
};
LanguageCatalog::LanguageCatalog() : messages_(std::make_unique<Messages>()), info_(built_in_language) {}
LanguageCatalog::~LanguageCatalog() = default;
LanguageCatalog::LanguageCatalog(LanguageCatalog&&) noexcept = default;
LanguageCatalog& LanguageCatalog::operator=(LanguageCatalog&&) noexcept = default;
bool LanguageCatalog::load(const std::filesystem::path& file, std::string_view expected_tag, std::string& error) {
    info_ = built_in_language;
    error.clear();
#if defined(RAINSTAR_GUI_DRAWING)
    const gui_forms::MessagePackReadResult read = (*messages_).catalog.load_file(file, expected_tag);
    if (!read) {
        error = "Language pack refused: " + std::string(gui_forms::message_pack_error_name(read.error)) + ".";
        return false;
    }
    info_ = paint_language(read.language);
    return true;
#else
    static_cast<void>(file);
    static_cast<void>(expected_tag);
    error = "Language packs need the GUI.Forms frontend.";
    return false;
#endif
}
std::string LanguageCatalog::text(std::string_view english) const {
#if defined(RAINSTAR_GUI_DRAWING)
    return std::string((*messages_).catalog.text(english));
#else
    return std::string(english);
#endif
}
std::size_t LanguageCatalog::size() const noexcept {
#if defined(RAINSTAR_GUI_DRAWING)
    return (*messages_).catalog.size();
#else
    return 0;
#endif
}
std::string LanguageCatalog::format(std::string_view english, const std::map<std::string, std::string, std::less<>>& arguments) const {
#if defined(RAINSTAR_GUI_DRAWING)
    std::vector<gui_forms::MessageArgument> list;
    list.reserve(arguments.size());
    for (const std::pair<const std::string, std::string>& argument : arguments) { list.push_back({argument.first, argument.second}); }
    return (*messages_).catalog.format(english, list);
#else
    std::string result(english);
    static_cast<void>(arguments);
    return result;
#endif
}
namespace {
LanguageCatalog active_catalog;
std::vector<LanguageInfo> languages{built_in_language};
std::string load_error;
} // namespace
std::string normalize_language_tag(std::string_view tag) {
#if defined(RAINSTAR_GUI_DRAWING)
    return gui_forms::normalize_language_tag(tag);
#else
    static_cast<void>(tag);
    return {};
#endif
}
std::vector<std::string> system_languages() {
#if defined(RAINSTAR_GUI_DRAWING)
    // The host OS's preferred languages, read by the toolkit's surface:
    // macOS CFLocaleCopyPreferredLanguages, Windows
    // GetUserPreferredUILanguages, Linux LANGUAGE and the message locale, the
    // browser's navigator.languages.
    std::vector<std::string> result = gui_forms::host_preferred_languages(gui_forms::Application::host_locale());
#else
    std::vector<std::string> result;
#endif
    if (result.empty()) { result.push_back(built_in_language.tag); }
    return result;
}
std::vector<LanguageInfo> discover_languages(const std::filesystem::path& folder) {
#if defined(RAINSTAR_GUI_DRAWING)
    std::vector<LanguageInfo> result;
    for (const gui_forms::AvailableLanguage& language :
         gui_forms::discover_message_packs(folder, toolkit_language(built_in_language))) {
        result.push_back(paint_language(language));
    }
    return result;
#else
    static_cast<void>(folder);
    return {built_in_language};
#endif
}
std::string match_language(const std::vector<std::string>& preferences, const std::vector<LanguageInfo>& available) {
#if defined(RAINSTAR_GUI_DRAWING)
    const std::vector<gui_forms::AvailableLanguage> choices = toolkit_languages(available);
    return gui_forms::match_language(preferences, choices, built_in_language.tag);
#else
    static_cast<void>(preferences);
    static_cast<void>(available);
    return built_in_language.tag;
#endif
}
void initialize_language(const std::filesystem::path& folder, std::string_view preference) {
    active_catalog = LanguageCatalog{};
    load_error.clear();
    languages = discover_languages(folder);
    // The user's choice in Settings > Language (or --language) wins; "system"
    // follows the host OS's preferred languages.
    const std::vector<std::string> requested = preference.empty() || preference == "system"
        ? system_languages() : std::vector<std::string>{std::string(preference)};
    const std::string selected = match_language(requested, languages);
    for (const LanguageInfo& info : languages) {
        if (info.tag == selected && !info.file.empty()) {
            if (!fetch_language_file(info.file)) { load_error = "The language pack could not be fetched."; break; }
            static_cast<void>(active_catalog.load(info.file, selected, load_error)); break;
        }
    }
}
const std::vector<LanguageInfo>& available_languages() { return languages; }
const LanguageInfo& current_language() { return active_catalog.info(); }
const std::string& language_load_error() { return load_error; }
std::string tr(std::string_view english) { return active_catalog.text(english); }
std::string tr_format(std::string_view english, const std::map<std::string, std::string, std::less<>>& arguments) {
    return active_catalog.format(english, arguments);
}
} // namespace paint
