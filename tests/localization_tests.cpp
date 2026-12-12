#include "localization.hpp"
#include "desktop.hpp"
#include "paths.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <stdexcept>
namespace {
void require(bool value, const char* message) { if (!value) { throw std::runtime_error(message); } }
void write(const std::filesystem::path& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary); file << text;
    require(static_cast<bool>(file), "write fixture");
}
std::string pack_text(const std::string& terms, const std::string& language = "fr-fr") {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<locale xml:lang=\"" + language +
        "\" name=\"Français\"><terms>" + terms + "</terms></locale>\n";
}
void run() {
    using paint::LanguageInfo;
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "plan-paint-language-tests";
    std::filesystem::create_directories(folder);
    const std::filesystem::path pack = folder / "locales-fr-fr.xml";
    const std::string valid = pack_text(
        "<term name=\"open-ellipsis\">Ouvrir…</term><term name=\"file-name\">Fichier {name}</term>"
        "<term name=\"smile\">&#x1F642;</term><term name=\"current-image\">Image actuelle</term>");
    write(pack, valid);
    paint::LanguageCatalog catalog;
    std::string error;
    require(catalog.load(pack, "fr-fr", error), "valid pack loads");
    require(catalog.text("open-ellipsis", "Open…") == "Ouvrir…", "message translated by name");
    require(catalog.text("absent", "Absent") == "Absent", "missing message uses compiled English");
    require(catalog.text("smile", "Smile") == "🙂", "character references decode");
    require(catalog.text_for("Current image") == "Image actuelle", "a declared value translates by its English");
    require(catalog.text_for("Not declared") == "Not declared", "an undeclared value shows as it came");
    const std::string bad[] = {
        pack_text("<term name=\"x\">a</term><term name=\"x\">b</term>"),
        pack_text("<term name=\"x\">a<b/></term>"),
        pack_text("<term name=\"x\">&bogus;</term>"),
        "<locale xml:lang=\"fr-fr\" name=\"F\" direction=\"bad\"><terms/></locale>",
        pack_text("", "en-us"),
        pack_text("") + "garbage",
        "<locale xml:lang=\"fr-fr\"><terms/></locale>",
        R"({"@language":"fr-fr","@name":"Français","@direction":"ltr","Open…":"Ouvrir…"})",
        std::string("<locale xml:lang=\"fr-fr\" name=\"") + char(0xc0) + char(0x80) + "\"/>"
    };
    for (const std::string& source : bad) {
        write(pack, source);
        require(!catalog.load(pack, "fr-fr", error) && !error.empty(), "reject malformed pack");
        require(catalog.text("open-ellipsis", "Open…") == "Open…" && catalog.info().tag == "en-us",
                "failed load clears previous language");
    }
    // A translation whose placeholders differ from its English message is
    // refused on its own (GUI.Forms' locale system): the pack loads, and that
    // message shows its English text with the value in place.
    write(pack, pack_text("<term name=\"file-name\">Fichier {other}</term><term name=\"open-ellipsis\">Ouvrir…</term>"));
    require(catalog.load(pack, "fr-fr", error), "a pack with a placeholder mismatch still loads");
    require(catalog.text("file-name", "File {name}") == "File {name}" && catalog.text("open-ellipsis", "Open…") == "Ouvrir…",
            "the mismatched entry shows English, the others are translated");
    require(catalog.format("file-name", "File {name}", {{"name", "a.png"}}) == "File a.png", "no broken sentence is shown");
    write(pack, valid);
    require(!catalog.load(pack, "de-de", error), "reject identity mismatch");
    const std::vector<LanguageInfo> languages{{"en-us", "English", false, {}}, {"fr-fr", "Français", false, {}},
        {"zh-cn", "简体中文", false, {}}, {"zh-tw", "繁體中文", false, {}}, {"he-il", "עברית", true, {}}, {"pa-in", "ਪੰਜਾਬੀ", false, {}}, {"pa-pk", "پنجابی", true, {}}};
    require(paint::normalize_language_tag("FR_ca.UTF-8") == "fr-ca", "POSIX locale normalization");
    require(paint::normalize_language_tag("iw_IL") == "he-il", "legacy Hebrew alias");
    require(paint::normalize_language_tag("../de-de").empty(), "no path traversal in tag");
    require(paint::match_language({"xx", "fr-CA"}, languages) == "fr-fr", "ordered regional fallback");
    require(paint::match_language({"zh-Hant-HK"}, languages) == "zh-tw", "traditional Chinese script");
    require(paint::match_language({"zh-Hans-SG"}, languages) == "zh-cn", "simplified Chinese script");
    require(paint::match_language({"en-GB", "fr"}, languages) == "en-us", "English preference wins");
    require(paint::match_language({"pa-Arab-PK"}, languages) == "pa-pk", "Punjabi script fallback");
    require(paint::match_language({"xx"}, languages) == "en-us", "unknown locale fallback");
    paint::initialize_language(folder, "fr-fr");
    require(paint::tr("open-ellipsis", "Open…") == "Ouvrir…", "selected catalog activated");
    require(paint::tr_format("file-name", "File {name}", {{"name", "unmodified-{name}.png"}}) == "Fichier unmodified-{name}.png",
            "substitutions not translated or recursively expanded");
    require(paint::tr_value("Current image") == "Image actuelle", "a declared value translates");
    paint::initialize_language(folder / "absent", "fr-fr");
    require(paint::tr("open-ellipsis", "Open…") == "Open…", "missing directory cannot remove English");
    paint::EditorSettings settings;
    settings.storage_path = (folder / "settings.txt").string();
    settings.language = "zh-tw"; settings.canvas_controls = true; settings.save();
    paint::EditorSettings restored; restored.storage_path = settings.storage_path; restored.load();
    require(restored.language == "zh-tw" && restored.canvas_controls, "settings round trip");
    std::filesystem::remove(pack);
    std::filesystem::remove(folder / "settings.txt");
    std::filesystem::remove(folder);
}
}
int main(int argc, char** argv) {
    try {
        if (argc > 1) {
            // The class: every pack Plan Paint ships loads, whole and without
            // a refused term. The source pack (locales-en-us.xml) is the
            // built-in language's template, which the catalog does not load;
            // GUI.Forms tools/message_packs.py check (paint-language-catalogs)
            // proves every message the source declares is in it.
            std::size_t count = 0;
            for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(paint::path_from_utf8(argv[1]))) {
                const std::string name = paint::path_to_utf8(entry.path().filename());
                if (name.rfind("locales-", 0) != 0 || entry.path().extension() != ".xml" || name == "locales-en-us.xml") { continue; }
                const std::string tag = name.substr(8, name.size() - 12);
                paint::LanguageCatalog pack;
                std::string error;
                require(pack.load(entry.path(), tag, error), error.c_str());
                require(pack.refused() == 0, "no bundled term is refused");
                require(pack.size() >= 679, "bundled pack includes interface and full help");
                ++count;
            }
            require(count >= 22, "all promised language packs are bundled");
        }
        run(); std::cout << "Language fallback, parser, locale and settings checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
