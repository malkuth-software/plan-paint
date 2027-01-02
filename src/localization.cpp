// Plan Paint's languages on the GUI.Forms locale system
// (gui_forms/text/messages/messages.hpp): the toolkit reads the host OS's
// preferred languages (gui_forms::Application::host_locale), loads the packs
// (the locale XML, languages/locales-<tag>.xml, keyed by message name) and
// refuses a broken entry, so a user never reads a message with a hole where
// a value belongs. English is compiled in at every call site and a missing
// key, a refused pack or an absent folder cannot remove it.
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
void message_id_literal_is_not_lowercase_dash_words() noexcept {}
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
// The messages whose English reaches a control as a value (tables of names,
// form labels, exceptions' text), declared so tr_value finds them by their
// English. Written by GUI.Forms tools/message_packs.py assign; kept by hand.
const gui_forms::Message declared_messages[] = {
#include "declared_messages.inc"
};
gui_forms::Message toolkit_message(MessageId id, std::string_view english) {
    const gui_forms::Message message{gui_forms::MessageName::from_text(id.value()), english};
    return message;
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
LanguageCatalog::LanguageCatalog() : messages_(std::make_unique<Messages>()), info_(built_in_language) {
#if defined(RAINSTAR_GUI_DRAWING)
    (*messages_).catalog.declare(declared_messages);
#endif
}
LanguageCatalog::~LanguageCatalog() = default;
LanguageCatalog::LanguageCatalog(LanguageCatalog&&) noexcept = default;
LanguageCatalog& LanguageCatalog::operator=(LanguageCatalog&&) noexcept = default;
bool LanguageCatalog::load(const std::filesystem::path& file, std::string_view expected_tag, std::string& error) {
    info_ = built_in_language;
    refused_ = 0;
    error.clear();
#if defined(RAINSTAR_GUI_DRAWING)
    const gui_forms::MessagePackReadResult read = (*messages_).catalog.load_file(file, expected_tag);
    refused_ = read.rejections.size();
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
std::string LanguageCatalog::text(MessageId id, std::string_view english) const {
#if defined(RAINSTAR_GUI_DRAWING)
    return std::string((*messages_).catalog.text(toolkit_message(id, english)));
#else
    static_cast<void>(id);
    return std::string(english);
#endif
}
std::string LanguageCatalog::text_for(std::string_view english) const {
#if defined(RAINSTAR_GUI_DRAWING)
    return std::string((*messages_).catalog.text_for(english));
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
std::string LanguageCatalog::format(MessageId id, std::string_view english,
                                    const std::map<std::string, std::string, std::less<>>& arguments) const {
#if defined(RAINSTAR_GUI_DRAWING)
    std::vector<gui_forms::MessageArgument> list;
    list.reserve(arguments.size());
    for (const std::pair<const std::string, std::string>& argument : arguments) { list.push_back({argument.first, argument.second}); }
    return (*messages_).catalog.format(toolkit_message(id, english), list);
#else
    static_cast<void>(id);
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
namespace {
// The pack a preference picks among the packs found: the user's choice in
// Settings > Language (or --language) wins; "system" follows the host OS's
// preferred languages.
std::string selected_tag(std::string_view preference) {
    const std::vector<std::string> requested = preference.empty() || preference == "system"
        ? system_languages() : std::vector<std::string>{std::string(preference)};
    return match_language(requested, languages);
}
} // namespace
void initialize_language(const std::filesystem::path& folder, std::string_view preference) {
    active_catalog = LanguageCatalog{};
    load_error.clear();
    languages = discover_languages(folder);
    const std::string selected = selected_tag(preference);
    for (const LanguageInfo& info : languages) {
        if (info.tag == selected && !info.file.empty()) {
            // Read the pack first and fetch it only when the read fails (the
            // browser copy fetches packs on demand): the file is never
            // checked and then opened (P1031).
            if (!active_catalog.load(info.file, selected, load_error)) {
                const LanguageFetch fetched = fetch_language_file(info);
                if (fetched == LanguageFetch::failed) {
                    load_error = "The language pack could not be fetched.";
                } else if (fetched == LanguageFetch::fetched) {
                    static_cast<void>(active_catalog.load(info.file, selected, load_error));
                }
            }
            break;
        }
    }
}
const LanguageInfo* language_for(std::string_view preference) {
    const std::string selected = selected_tag(preference);
    for (const LanguageInfo& info : languages) {
        if (info.tag == selected) { return &info; }
    }
    return nullptr;
}
LanguageSwitch switch_language(std::string_view preference) {
    const LanguageInfo* const chosen = language_for(preference);
    if (chosen == nullptr || (*chosen).tag == active_catalog.info().tag) { return LanguageSwitch::unchanged; }
    if ((*chosen).file.empty()) {
        // The built-in English: the call sites' own text.
        active_catalog = LanguageCatalog{};
        load_error.clear();
        return LanguageSwitch::switched;
    }
    // The pack is read into a catalog of its own, so a refused or missing
    // pack leaves the language in force as it was.
    LanguageCatalog next;
    std::string error;
    if (!next.load((*chosen).file, (*chosen).tag, error)) {
        load_error = error;
        return LanguageSwitch::missing;
    }
    active_catalog = std::move(next);
    load_error.clear();
    return LanguageSwitch::switched;
}
const std::vector<LanguageInfo>& available_languages() { return languages; }
const LanguageInfo& current_language() { return active_catalog.info(); }
const std::string& language_load_error() { return load_error; }
std::string tr(MessageId id, std::string_view english) { return active_catalog.text(id, english); }
std::string tr_format(MessageId id, std::string_view english,
                      const std::map<std::string, std::string, std::less<>>& arguments) {
    return active_catalog.format(id, english, arguments);
}
std::string tr_value(std::string_view english) { return active_catalog.text_for(english); }
} // namespace paint
