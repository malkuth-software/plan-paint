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
} // namespace
HelpBook::HelpBook(gf::StableId id) : Control(std::move(id)) {}
void HelpBook::initialize_control_tree() {
    // Under the book's own ID: a window holds each stable ID once, and the
    // ribbon's help button is "help".
    viewer_ = gf::make_control<gf::HelpBookViewer>(gf::StableId("help-book.viewer"));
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
std::unique_ptr<gf::HelpBookSystem> make_help_system() {
    gf::HelpBookSystemOptions options{};
    options.stable_id = "help";
    options.built_in_language = "en-us";
    options.window_title = tr("plan-paint-help", "Plan Paint Help");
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
            records += "        <help>" + xml_escaped(body) + "</help>\n";
        }
        records += "      </control>\n";
    }
    if (records.empty()) {
        return {};
    }
    std::string xml = "<locale xml:lang=\"" + xml_escaped(language.tag) + "\" name=\"" + xml_escaped(language.name) +
                      "\" direction=\"" + (language.right_to_left ? "rtl" : "ltr") + "\">\n";
    xml += "  <controls>\n    <control name=\"help\">\n";
    xml += records;
    xml += "    </control>\n  </controls>\n</locale>\n";
    return xml;
}
} // namespace paint::forms
