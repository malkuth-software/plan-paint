#pragma once
#include <gui_forms/components/business_card/business_card.hpp>
#include <gui_forms/basic_controls.hpp>
#include <gui_forms/controls/help_book_system.hpp>
#include <gui_forms/controls/help_book_viewer.hpp>
#include <memory>
#include <string>
namespace paint::forms {
// The help pane beside the canvas: GUI.Forms' help book viewer (contents,
// index and search beside the page, its top bar in the toolkit's theme)
// above Malkuthsoft's card. The pages are help_records.hpp's records,
// shown through the editor's HelpBookSystem (make_help_system), which
// offers this pane's viewer as its docked book.
class HelpBook final : public gui_forms::Control {
  public:
    explicit HelpBook(gui_forms::StableId id);
    static constexpr bool initialize_tree_after_construction = true;
    void initialize_control_tree();
    void arrange(gui_forms::Rect bounds) override;
    [[nodiscard]] const std::shared_ptr<gui_forms::HelpBookViewer>& viewer() const { return viewer_; }
    // Malkuthsoft's card at the foot of the pane: GUI.Forms' business card
    // on the page, printing the process identity (identity.hpp). A click
    // opens it in the hand over the window; there its website goes to the
    // website opener. Holding D while right-clicking its vendor name toggles
    // GUI.Forms' diagnostic overlay. The pane owns it.
    [[nodiscard]] gui_forms::BusinessCard& card() { return *card_; }

  private:
    std::shared_ptr<gui_forms::HelpBookViewer> viewer_;
    std::shared_ptr<gui_forms::BusinessCard> card_;
    // The card in the hand whose website request is subscribed (the window's
    // own card, kept while put away; observed, never owned).
    std::weak_ptr<gui_forms::BusinessCard> hand_card_;
    gui_forms::SubscriptionToken card_open_{};
    gui_forms::SubscriptionToken hand_website_{};
    // The page card asked to open: shows the window's card in the hand and
    // routes its website request to the opener.
    void card_open_requested(gui_forms::BusinessCardRequest& request);
    void website_requested(gui_forms::BusinessCardRequest& request);
    void on_dispose() noexcept override;
};
// Plan Paint's help: the records of help_records.hpp, the built-in command
// records, and the language in force as a translation (its packs' terms
// for each record's English, see help_translation_xml). F1 is the
// editor's (it opens and closes the pane), so the system leaves the keys.
std::unique_ptr<gui_forms::HelpBookSystem> make_help_system();
// The help viewer's and the help book's labels in the language in force.
gui_forms::HelpBookViewerLabels help_viewer_labels();
gui_forms::HelpBookLabels help_book_labels();
// The language in force, after a change at run time: the system's
// translation (or the built-in English) and the docked viewer's labels. The
// system's own options keep the labels it was made with, so a help window
// or a popup opened later shows those until Plan Paint starts again.
void apply_help_language(gui_forms::HelpBookSystem& system, gui_forms::HelpBookViewer& docked);
// The language in force's help records as a GUI.Forms locale file: each
// record whose title or body the language pack translates, under the
// pack's tag and direction. Empty for English.
std::string help_translation_xml();
} // namespace paint::forms
