#pragma once
#include "paths.hpp" // std::filesystem::path, and the UTF-8 conversions
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
namespace paint {
// A message's name: one or more words of ASCII lower-case letters and digits
// joined by single '-' (GUI.Forms' message names). A literal is checked when
// Plan Paint is compiled.
constexpr bool valid_message_id(std::string_view id) noexcept {
    if (id.empty() || id.size() > 128) { return false; }
    char previous = '-';
    for (const char character : id) {
        const bool word = (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9');
        if (!word && !(character == '-' && previous != '-')) { return false; }
        previous = character;
    }
    return previous != '-';
}
// Not constexpr: called from MessageId's constructor, it makes an invalid
// literal fail to compile.
void message_id_literal_is_not_lowercase_dash_words() noexcept;
class MessageId {
  public:
    template <std::size_t Size>
    consteval MessageId(const char (&literal)[Size]) : value_(literal, Size - 1) {
        if (literal[Size - 1] != '\0' || !valid_message_id(value_)) { message_id_literal_is_not_lowercase_dash_words(); }
    }
    constexpr std::string_view value() const noexcept { return value_; }
  private:
    std::string_view value_;
};
struct LanguageInfo {
    std::string tag, name;
    bool right_to_left = false;
    std::filesystem::path file;
};
// One language's messages, held by GUI.Forms' MessageCatalog
// (gui_forms/text/messages/messages.hpp), read from the locale XML
// (languages/locales-<tag>.xml, keyed by message name): a refused pack
// leaves English, and a refused entry (a placeholder mismatch, a control
// character) shows its English text.
class LanguageCatalog {
  public:
    LanguageCatalog();
    ~LanguageCatalog();
    LanguageCatalog(LanguageCatalog&&) noexcept;
    LanguageCatalog& operator=(LanguageCatalog&&) noexcept;
    bool load(const std::filesystem::path& file, std::string_view expected_tag, std::string& error);
    std::string text(MessageId id, std::string_view english) const;
    // The translation of the declared message (src/declared_messages.inc)
    // whose English is `english`: for text that reaches a control as a value
    // (a table of names, a form's label, an exception's text). Anything else
    // shows as it came.
    std::string text_for(std::string_view english) const;
    // text(id, english) with each {name} an argument names replaced, once.
    std::string format(MessageId id, std::string_view english,
                       const std::map<std::string, std::string, std::less<>>& arguments) const;
    const LanguageInfo& info() const noexcept { return info_; }
    std::size_t size() const noexcept;
    // The terms the last load refused one by one (their English shows).
    std::size_t refused() const noexcept { return refused_; }
  private:
    struct Messages;
    std::unique_ptr<Messages> messages_;
    LanguageInfo info_;
    std::size_t refused_ = 0;
};
// GUI.Forms' one spelling of a language tag (gui_forms::normalize_language_tag).
std::string normalize_language_tag(std::string_view tag);
// The host OS's preferred languages, as GUI.Forms reads them in its surface
// (gui_forms::Application::host_locale); English when it names none.
std::vector<std::string> system_languages();
std::filesystem::path application_language_directory();
std::string match_language(const std::vector<std::string>& preferences, const std::vector<LanguageInfo>& available);
std::vector<LanguageInfo> discover_languages(const std::filesystem::path& folder);
// What fetch_language_file did for a pack the program could not read.
enum class LanguageFetch { none, fetched, failed };
// Fetches the language pack `pack` where the platform fetches packs on
// demand (the browser copy: a translation is fetched from the page's site
// when it is chosen, not packed with the page) and keeps it at pack.file:
// fetched, or failed. Elsewhere the packs are installed beside the program
// and nothing is fetched: none. Called after a read of pack.file failed, so
// the file is never checked and then opened (P1031).
LanguageFetch fetch_language_file(const LanguageInfo& pack);
// English literals at call sites are the compiled-in source of truth. A missing
// key, corrupt pack or absent language directory can never remove that fallback.
void initialize_language(const std::filesystem::path& folder, std::string_view preference = "system");
// What switch_language did: the preference picks the language in force
// (unchanged); the language now in force is the one it picks (switched);
// or its pack could not be read and the language in force stays (missing:
// the browser copy fetches it, request_page_file, and switches again once
// keep_language_file has kept it).
enum class LanguageSwitch { unchanged, switched, missing };
// The language in force, changed at run time (Settings > Language): every
// tr, tr_format and tr_value answers in it from here on. The program shows
// it by building its text again (Editor::apply_language).
LanguageSwitch switch_language(std::string_view preference);
// The pack `preference` picks among the packs found, or null.
const LanguageInfo* language_for(std::string_view preference);
// Where the browser copy's page has `pack` (relative to the page, as
// gui_forms::request_page_file takes it).
std::string language_page_path(const LanguageInfo& pack);
// Keeps a fetched pack at pack.file for the run; false when it cannot.
bool keep_language_file(const LanguageInfo& pack, const std::vector<std::byte>& bytes);
const std::vector<LanguageInfo>& available_languages();
const LanguageInfo& current_language();
const std::string& language_load_error();
// A message: its name and its English, declared together where it is shown
// (`tr("open", "Open…")`). GUI.Forms tools/message_packs.py reads these to
// write the source pack (languages/locales-en-us.xml) and check the packs.
std::string tr(MessageId id, std::string_view english);
std::string tr_format(MessageId id, std::string_view english,
                      const std::map<std::string, std::string, std::less<>>& arguments);
// A text that reaches a control as a value; LanguageCatalog::text_for.
std::string tr_value(std::string_view english);
} // namespace paint
