#include "localization.hpp"
#include "forms/help.hpp"
#include "forms/identity.hpp"
#include "help_content.hpp"
#include <algorithm>
namespace paint::forms {
namespace gf = gui_forms;
namespace {
class HelpHeader final : public gf::Button {
  public:
    HelpHeader(gf::StableId id, std::string text, bool expanded)
        : Button(std::move(id), "  " + text), expanded_(expanded) {}
    void set_expanded(bool expanded) {
        expanded_ = expanded;
        invalidate(gf::Dirty::paint);
    }
    void on_paint(gf::Painter& painter, gf::Rect damage) override {
        Button::on_paint(painter, damage);
        double y = client_rectangle().height * 0.5;
        for (int row = 0; row < 7; ++row) {
            if (expanded_) {
                painter.draw_line({5.0 + row * 0.5, y - 3 + row}, {12.0 - row * 0.5, y - 3 + row},
                                  gf::Color::rgba(0, 0, 0), 1);
            } else {
                double width = 3 - std::abs(row - 3);
                painter.draw_line({6, y - 3 + row}, {6 + width, y - 3 + row}, gf::Color::rgba(0, 0, 0), 1);
            }
        }
    }

  private:
    bool expanded_;
};
// The book's fixed head behind the close box and the title: sticky-note paper
// down to the rule under the title. It lies above the scrolled topics, so
// they pass under the rule instead of over the close box and the title.
class HelpHeaderBar final : public gf::Control {
  public:
    explicit HelpHeaderBar(gf::StableId id) : Control(std::move(id)) {}
    void on_paint(gf::Painter& painter, gf::Rect) override {
        const gf::Rect bounds = client_rectangle();
        // Inside the book's one-point border, which stays visible.
        painter.fill_rect({1, 1, std::max(0.0, bounds.width - 1), rule_y - 1}, gf::Color::rgba(255, 255, 211));
        painter.draw_line({12, rule_y}, {std::max(12.0, bounds.width - 13), rule_y},
                          gf::Color::rgba(190, 185, 146), 1);
    }
    static constexpr double rule_y = 44;
};
} // namespace
HelpBook::HelpBook(gf::StableId id) : ScrollableControl(std::move(id)) {
    auto_scroll = true;
    // Sticky-note yellow buttons and black text: the package's .help-book rules.
    static_cast<void>(add_class("help-book"));
}
void HelpBook::initialize_control_tree() {
    close_ = gf::make_control<gf::Button>(gf::StableId("help-close"), "×");
    (*close_).font = gf::FontSpec{gf::FontRole::control, 24, 400, false};
    (*close_).accessible_name = tr("close-paint-help", "Close Paint Help");
    title_ = gf::make_control<gf::Label>(gf::StableId("help-title"), tr("plan-paint-help", "Plan Paint Help"));
    introduction_ = gf::make_control<gf::Label>(gf::StableId("help-welcome"), tr_value(help_welcome));
    for (const std::shared_ptr<gf::Label>& label : {title_, introduction_}) {
        (*label).font = stxlib::Optional<gf::FontSpec>::of(gf::FontSpec{gf::FontRole::control, 18, 400, false});
        (*label).text_wrapping = gf::TextWrapping::word;
        if (current_language().right_to_left) { (*label).alignment = gf::HorizontalAlignment::end; }
    }
    add_child(introduction_);
    for (std::size_t i = 0; i < std::size(help_topics); ++i) {
        const HelpTopic& topic = help_topics[i];
        std::shared_ptr<gf::Button> header = gf::make_control<HelpHeader>(
            gf::StableId("help-topic-" + std::to_string(i)), tr_value(topic.title), topic.open);
        (*header).font = gf::FontSpec{gf::FontRole::control, 18, 400, false};
        (*header).text_alignment = gf::ContentAlignment::middle_left;
        (*header).content_padding = {4, 1, 4, 1};
        (*header).accessible_name = tr_value(topic.title);
        subscriptions_.push_back((*header).clicked().subscribe(
            *this, gf::Delegate<gf::ButtonBase&>::bind<HelpBook, &HelpBook::toggle>(*this)));
        std::shared_ptr<gf::Label> body = gf::make_control<gf::Label>(
            gf::StableId("help-body-" + std::to_string(i)), tr_value(topic.body));
        (*body).font = stxlib::Optional<gf::FontSpec>::of(gf::FontSpec{gf::FontRole::control, 18, 400, false});
        (*body).text_wrapping = gf::TextWrapping::word;
        if (current_language().right_to_left) { (*body).alignment = gf::HorizontalAlignment::end; }
        (*body).visible = topic.open;
        headers_.push_back(header);
        bodies_.push_back(body);
        add_child(header);
        add_child(body);
    }
    card_ = gf::make_control<gf::BusinessCard>(gf::StableId("business-card"), gf::BusinessCardPresentation::page);
    add_child(card_);
    // The fixed head comes after the scrolled content, so it paints over it
    // and takes the pointer there; the close box and the title lie above it.
    header_ = gf::make_control<HelpHeaderBar>(gf::StableId("help-header"));
    add_child(header_);
    add_child(close_);
    add_child(title_);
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
    ScrollableControl::on_dispose();
}
gf::Event<gf::ButtonBase&>& HelpBook::close_clicked() {
    return (*close_).clicked();
}
void HelpBook::toggle(gf::ButtonBase& button) {
    std::size_t index = std::stoul(std::string(button.stable_id().value().substr(11)));
    bool open = !(*bodies_[index]).visible.read();
    (*bodies_[index]).visible = open;
    (*std::static_pointer_cast<HelpHeader>(headers_[index])).set_expanded(open);
    invalidate(gf::Dirty::layout | gf::Dirty::paint);
}
void HelpBook::arrange(gf::Rect bounds) {
    arrange_self(bounds);
    double width = std::max(1.0, bounds.width - 40);
    double y = 52;
    set_child_layout(close_, {10, 9, 30, 30});
    // Never less than nothing, at any width the pane is arranged at.
    set_child_layout(title_, {48, 12, std::max(0.0, width - 36), 28});
    std::vector<gf::Rect> rectangles;
    std::vector<std::shared_ptr<gf::Control>> controls{introduction_};
    for (std::size_t i = 0; i < headers_.size(); ++i) {
        controls.push_back(headers_[i]);
        if ((*bodies_[i]).visible.read()) {
            controls.push_back(bodies_[i]);
        }
    }
    for (const std::shared_ptr<gf::Control>& control : controls) {
        double height = std::max(24.0, (*control).measure({width, 100000}).height);
        rectangles.push_back({12, y, width, height});
        y += height + 7;
    }
    // The card, centred under the topics at most 300 points wide; its
    // measure includes the margin it keeps for its shadow and tilt.
    const gf::Size card_size = (*card_).measure({std::clamp(width - 24, 0.0, 300.0), 100000});
    controls.push_back(card_);
    rectangles.push_back({12 + (width - card_size.width) * 0.5, y + 12, card_size.width, card_size.height});
    y += 12 + card_size.height + 12;
    arrange_scroll_viewport({bounds.width, bounds.height}, {width + 24, y + 5});
    // The head spans the viewport, not the scroll bar beside it.
    set_child_layout(header_, {0, 0, std::max(1.0, viewport_rectangle().width), HelpHeaderBar::rule_y + 1});
    gf::Point offset = scroll_position();
    for (std::size_t i = 0; i < controls.size(); ++i) {
        gf::Rect rectangle = rectangles[i];
        rectangle.y -= offset.y;
        set_child_layout(controls[i], rectangle);
    }
}
void HelpBook::on_paint(gf::Painter& painter, gf::Rect) {
    gf::Rect bounds = client_rectangle();
    painter.fill_rect(bounds, gf::Color::rgba(255, 255, 211));
    painter.stroke_rect(bounds, gf::Color::rgba(160, 157, 125), 1);
}
} // namespace paint::forms
