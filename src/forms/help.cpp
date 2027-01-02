#include "localization.hpp"
#include "forms/help.hpp"
#include "forms/identity.hpp"
#include "help_records.hpp"
#include <algorithm>
#include <cstddef>
#include <string_view>
namespace paint::forms {
namespace gf = gui_forms;
namespace {
// The pane's card strip: the card's measured height and air above and
// below it.
constexpr double card_air = 12;
std::string xml_escaped(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char byte : text) {
        if (byte == '&') {
            escaped += "&amp;";
        } else if (byte == '<') {
            escaped += "&lt;";
        } else if (byte == '>') {
            escaped += "&gt;";
        } else if (byte == '"') {
            escaped += "&quot;";
        } else {
            escaped += byte;
        }
    }
    return escaped;
}
// "1. Votre première image" without "1. ": the contents order numbers
// the pages.
std::string without_number(std::string title) {
    std::size_t digits = 0;
    while (digits < title.size() && title[digits] >= '0' && title[digits] <= '9') {
        ++digits;
    }
    if (digits > 0 && digits + 1 < title.size() && title[digits] == '.' && title[digits + 1] == ' ') {
        title.erase(0, digits + 2);
    }
    return title;
}
// An ASCII letter or digit: a Latin word goes on past it. Other scripts are
// not split into words here (Chinese and Japanese write none, and inflected
// scripts add endings to the word), so their match is the word's text alone.
bool word_byte(const char byte) {
    const unsigned char value = static_cast<unsigned char>(byte);
    return (value >= '0' && value <= '9') || (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z');
}
// Whether `position` of `text` is inside a markdown link already made.
bool inside_link(const std::string& text, const std::size_t position) {
    const std::size_t open = text.rfind('[', position);
    if (open == std::string::npos) {
        return false;
    }
    const std::size_t close = text.rfind(')', position);
    return close == std::string::npos || close < open;
}
// A translated body with its record's Show me links again: each link's
// word, as the pack translates it, becomes the link where the body first
// says it as a whole word (help-records.py's rule for the English). A word
// the translation does not say is left out, never guessed.
std::string with_links(std::string body, const std::string_view stable_id) {
    for (const HelpRecordLink& link : help_record_links) {
        if (link.stable_id != stable_id) {
            continue;
        }
        const std::string word = tr_value(link.word);
        if (word.empty()) {
            continue;
        }
        std::size_t position = body.find(word);
        while (position != std::string::npos) {
            const std::size_t end = position + word.size();
            const bool starts = position == 0 || (!word_byte(body[position - 1]) && body[position - 1] != '[');
            const bool ends = end == body.size() || (!word_byte(body[end]) && body[end] != ']');
            if (starts && ends && !inside_link(body, position)) {
                break;
            }
            position = body.find(word, position + 1);
        }
        if (position == std::string::npos) {
            continue;
        }
        const std::string linked = "[" + word + "](" + std::string(link.target) + " \"show\")";
        body.replace(position, word.size(), linked);
    }
    return body;
}
} // namespace
HelpBook::HelpBook(gf::StableId id) : Control(std::move(id)) {}
void HelpBook::initialize_control_tree() {
    viewer_ = gf::make_control<gf::HelpBookViewer>(gf::StableId("help-viewer"));
    add_child(viewer_);
    card_ = gf::make_control<gf::BusinessCard>(gf::StableId("business-card"), gf::BusinessCardPresentation::page);
    add_child(card_);
    card_open_ = (*card_).open_requested().subscribe(
        *this, gf::Delegate<gf::BusinessCardRequest&>::bind<HelpBook, &HelpBook::card_open_requested>(*this));
}
void HelpBook::card_open_requested(gf::BusinessCardRequest& request) {
    gf::BorrowedPointer<gf::Window> window = attached_window();
    if (!window) { return; }
    // Shown here rather than by the card's default, so the hand card's
    // website request is routed before it can be pressed.
    static_cast<void>(gf::show_business_card(*window));
    request.handled = true;
    const std::shared_ptr<gf::BusinessCard> hand = gf::shown_business_card(*window);
    if (hand == nullptr || hand == hand_card_.lock()) { return; }
    hand_website_.disconnect();
    hand_card_ = hand;
    hand_website_ = (*hand).website_requested().subscribe(
        *this, gf::Delegate<gf::BusinessCardRequest&>::bind<HelpBook, &HelpBook::website_requested>(*this));
}
void HelpBook::website_requested(gf::BusinessCardRequest& request) {
    const WebsiteOpener opener = website_opener();
    const std::string& address = gf::program_identity().website;
    if (opener != nullptr && !address.empty()) {
        opener(address);
        request.handled = true;
    }
}
void HelpBook::on_dispose() noexcept {
    card_open_.disconnect();
    hand_website_.disconnect();
    hand_card_.reset();
    Control::on_dispose();
}
void HelpBook::arrange(gf::Rect bounds) {
    arrange_self(bounds);
    // The card, centred under the book at most 300 points wide; its
    // measure includes the margin it keeps for its shadow and tilt.
    const double width = std::max(1.0, bounds.width - 2 * card_air);
    const gf::Size card_size = (*card_).measure({std::min(300.0, width), 100000});
    const double strip = card_size.height + 2 * card_air;
    const double book_height = std::max(0.0, bounds.height - strip);
    set_child_layout(viewer_, {0, 0, bounds.width, book_height});
    set_child_layout(card_, {(bounds.width - card_size.width) * 0.5, book_height + card_air, card_size.width,
                             card_size.height});
}
gf::HelpBookViewerLabels help_viewer_labels() {
    gf::HelpBookViewerLabels labels{};
    labels.contents = tr("help-contents", "Contents");
    labels.index = tr("help-index", "Index");
    labels.search = tr("search", "Search");
    labels.hide = tr("help-hide", "Hide");
    labels.show = tr("help-show", "Show");
    labels.back = tr("help-back", "Back");
    labels.forward = tr("help-forward", "Forward");
    labels.home = tr("home", "Home");
    labels.print = tr("print", "Print");
    labels.find = tr("help-find", "Find");
    labels.show_me = tr("help-show-me", "Show me");
    labels.dock = tr("help-dock", "Dock");
    labels.window = tr("help-window", "Window");
    labels.close = tr("help-close", "Close help");
    labels.find_previous = tr("previous", "Previous");
    labels.find_next = tr("next", "Next");
    labels.results = tr("help-search-results", "Search results");
    labels.nothing_found = tr("help-nothing-found", "Nothing found.");
    labels.index_placeholder = tr("help-type-a-keyword", "Type a keyword");
    labels.search_placeholder = tr("help-search-help", "Search help");
    labels.find_placeholder = tr("help-find-in-page", "Find in page");
    labels.print_footer = tr("help-page-of", "Page {0} of {1}");
    labels.print_failed = tr("help-page-could-not-be-printed", "The page could not be printed.");
    return labels;
}
gf::HelpBookLabels help_book_labels() {
    gf::HelpBookLabels labels{};
    labels.note = tr("help-note", "Note");
    labels.tip = tr("help-tip", "Tip");
    labels.caution = tr("help-caution", "Caution");
    labels.show_me = tr("help-show-me", "Show me");
    labels.close = tr("help-close", "Close help");
    return labels;
}
void apply_help_language(gf::HelpBookSystem& system) {
    const std::string translation = help_translation_xml();
    if (translation.empty()) {
        system.use_built_in_language(true);
    } else {
        system.use_built_in_language(false);
        static_cast<void>(system.load_translation(translation));
    }
    system.relabel(help_viewer_labels(), help_book_labels(), tr("help-more", "More..."),
                   tr("plan-paint-help", "Plan Paint Help"));
}
std::unique_ptr<gf::HelpBookSystem> make_help_system() {
    gf::HelpBookSystemOptions options{};
    options.stable_id = "help";
    options.built_in_language = "en-us";
    options.window_title = tr("plan-paint-help", "Plan Paint Help");
    options.labels = help_viewer_labels();
    options.book_labels = help_book_labels();
    options.more = tr("help-more", "More...");
    options.home = "help.welcome";
    options.help_keys = false;
    std::unique_ptr<gf::HelpBookSystem> system = std::make_unique<gf::HelpBookSystem>(std::move(options));
    static_cast<void>((*system).load_built_in(help_built_in_xml));
    (*system).add_topics(help_records);
    const std::string translation = help_translation_xml();
    if (!translation.empty()) {
        static_cast<void>((*system).load_translation(translation));
    }
    return system;
}
std::string help_translation_xml() {
    const LanguageInfo& language = current_language();
    if (language.tag.empty() || language.tag == "en-us") {
        return {};
    }
    std::string records;
    for (const HelpRecordSource& source : help_record_sources) {
        const std::string title = source.title.empty() ? std::string() : tr_value(source.title);
        const std::string body = tr_value(source.body);
        const bool title_translated = !title.empty() && title != source.title;
        const bool body_translated = body != source.body;
        if (!title_translated && !body_translated) {
            continue;
        }
        // The records' stable IDs are "help.<name>", nested as the file
        // nests them.
        const std::string_view name = source.stable_id.substr(source.stable_id.find('.') + 1);
        records += "      <control name=\"" + xml_escaped(name) + "\"";
        if (title_translated) {
            records += " text=\"" + xml_escaped(without_number(title)) + "\"";
        }
        records += ">\n";
        if (body_translated) {
            records += "        <help>" + xml_escaped(with_links(body, source.stable_id)) + "</help>\n";
        }
        records += "      </control>\n";
    }
    // The commands the links show: their labels and help lines where the
    // pack translates them (a card and a task file show these).
    std::string commands;
    for (const HelpCommandSource& command : help_command_sources) {
        const std::string text = tr_value(command.text);
        const std::string line = tr_value(command.help_line);
        const bool text_translated = text != command.text;
        const bool line_translated = line != command.help_line;
        if (!text_translated && !line_translated) {
            continue;
        }
        commands += "    <control name=\"" + xml_escaped(command.target) + "\"";
        if (text_translated) {
            commands += " text=\"" + xml_escaped(text) + "\"";
        }
        if (line_translated) {
            commands += " help-line=\"" + xml_escaped(line) + "\"";
        }
        commands += "/>\n";
    }
    if (records.empty() && commands.empty()) {
        return {};
    }
    std::string xml = "<locale xml:lang=\"" + xml_escaped(language.tag) + "\" name=\"" + xml_escaped(language.name) +
                      "\" direction=\"" + (language.right_to_left ? "rtl" : "ltr") + "\">\n";
    xml += "  <controls>\n";
    xml += commands;
    xml += "    <control name=\"help\">\n";
    xml += records;
    xml += "    </control>\n  </controls>\n</locale>\n";
    return xml;
}
} // namespace paint::forms
