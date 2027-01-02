#include "forms/editor.hpp"
#include "localization.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
namespace paint::forms {
namespace gf = gui_forms;
namespace {
std::array<std::string, 3> position_names() {
    return {tr("canvas-x", "Canvas X"), tr("canvas-y", "Canvas Y"), tr("step-pixels", "Step (pixels)")};
}
std::array<std::string, 12> action_names() {
    return {tr("move-to-position", "Move to position"), tr("primary-click", "Primary click"), tr("alt-click", "Alt click"),
        tr("start-stroke", "Start stroke"), tr("finish-stroke", "Finish stroke"), tr("undo", "Undo"), tr("move-left", "Move left"), tr("move-right", "Move right"),
        tr("move-up", "Move up"), tr("move-down", "Move down"), tr("focus-canvas", "Focus canvas"), tr("reset-view-upright", "Reset view upright")};
}
} // namespace
void Editor::apply_canvas_control_texts() {
    (*canvas_controls_).accessible_name = tr("canvas-controls", "Canvas controls");
    const std::array<std::string, 3> names = position_names();
    for (std::size_t i = 0; i < names.size(); ++i) {
        (*canvas_position_labels_[i]).text = names[i];
        (*canvas_positions_[i]).accessible_name = names[i];
    }
    const std::array<std::string, 12> actions = action_names();
    for (std::size_t i = 0; i < canvas_actions_.size() && i < actions.size(); ++i) {
        (*canvas_actions_[i]).text = actions[i];
        (*canvas_actions_[i]).accessible_name = actions[i];
    }
    (*canvas_alt_).text = tr("use-alt-color", "Use Alt color");
    (*canvas_shift_).text = tr("constrain-shape", "Constrain shape");
    (*canvas_center_).text = tr("draw-from-center", "Draw from center");
}
void Editor::initialize_canvas_controls() {
    canvas_controls_ = gf::make_control<gf::Panel>(gf::StableId("canvas-controls"));
    (*canvas_controls_).accessible_name = tr("canvas-controls", "Canvas controls");
    add_child(canvas_controls_);
    const std::array<std::string, 3> names = position_names();
    for (int i = 0; i < 3; ++i) {
        std::shared_ptr<gf::Label> label = gf::make_control<gf::Label>(
            gf::StableId("canvas-position-label-" + std::to_string(i)), names[static_cast<std::size_t>(i)]);
        (*label).set_requested_bounds({10 + i * 165.0, 4, 155, 22});
        (*canvas_controls_).add_child(label);
        canvas_position_labels_[static_cast<std::size_t>(i)] = label;
        canvas_positions_[i] = gf::make_control<gf::NumericUpDown>(
            gf::StableId("canvas-position-" + std::to_string(i)));
        gf::NumericUpDown& field = *canvas_positions_[i];
        field.accessible_name = names[static_cast<std::size_t>(i)];
        field.set_range(i == 2 ? 1 : 0, 100000);
        field.value = i == 2 ? 1 : 0;
        field.set_requested_bounds({10 + i * 165.0, 26, 150, 28});
        (*canvas_controls_).add_child(canvas_positions_[i]);
    }
    const std::array<std::string, 12> names2 = action_names();
    for (int i = 0; i < 12; ++i) {
        std::shared_ptr<gf::Button> button = gf::make_control<gf::Button>(
            gf::StableId("canvas-action-" + std::to_string(i)), names2[static_cast<std::size_t>(i)]);
        (*button).accessible_name = names2[static_cast<std::size_t>(i)];
        (*button).use_mnemonic = false;
        subscriptions_.push_back((*button).clicked().subscribe(
            *this, gf::Delegate<gf::ButtonBase&>::bind<Editor, &Editor::canvas_control_clicked>(*this)));
        canvas_actions_.push_back(button);
        (*canvas_controls_).add_child(button);
    }
    canvas_alt_ = gf::make_control<gf::CheckBox>(gf::StableId("canvas-alternate"), tr("use-alt-color", "Use Alt color"));
    canvas_shift_ = gf::make_control<gf::CheckBox>(gf::StableId("canvas-constrain"), tr("constrain-shape", "Constrain shape"));
    canvas_center_ = gf::make_control<gf::CheckBox>(gf::StableId("canvas-center"), tr("draw-from-center", "Draw from center"));
    int index = 0;
    for (const std::shared_ptr<gf::CheckBox>& field : {canvas_alt_, canvas_shift_, canvas_center_}) {
        (*field).set_requested_bounds({515, 3 + index++ * 19.0, 250, 22});
        (*canvas_controls_).add_child(field);
    }
}
void Editor::arrange_canvas_controls(gf::Rect area) {
    (*canvas_controls_).visible = settings.canvas_controls && !pattern_editing;
    set_child_layout(canvas_controls_, area);
    // Six columns in the area less its 10-unit margins, each a face and a
    // 5-unit gap. A column is never narrower than its gap, so no face is
    // negative at any size the editor is arranged at (under 50 units
    // across, (area.width - 20) / 6 - 5 was, and the bounds were refused).
    const double width = std::max(5.0, (area.width - 20) / 6);
    for (std::size_t i = 0; i < canvas_actions_.size(); ++i) {
        (*canvas_actions_[i]).set_requested_bounds(
            {10 + static_cast<double>(i % 6) * width, 60 + static_cast<double>(i / 6) * 34, width - 5, 30});
    }
    (*canvas_positions_[0]).set_range(0, std::max(0, document.image.width - 1));
    (*canvas_positions_[1]).set_range(0, std::max(0, document.image.height - 1));
}
void Editor::canvas_control_pointer(gf::PointerAction action, gf::PointerButton button) {
    gf::Control::Ptr focus = window() ? (*window()).focused_control() : gf::Control::Ptr{};
    gf::PointerEvent event{action, button, canvas().point_to_window(screen({canvas_position_.x + 0.5, canvas_position_.y + 0.5}))};
    if ((*canvas_shift_).checked.read()) { event.modifiers = event.modifiers | gf::Modifier::shift; }
    if ((*canvas_center_).checked.read()) { event.modifiers = event.modifiers | gf::Modifier::control; }
    canvas_control_dispatch_ = true;
    pointer(event);
    canvas_control_dispatch_ = false;
    // A latched gesture must leave all controls reachable by switch, voice and
    // keyboard. Only synthetic moves advance it; physical hover cannot draw.
    canvas().set_pointer_capture(false);
    if (focus && window()) { static_cast<void>((*window()).request_focus(focus)); }
    canvas().prepare_display();
    prepare_stamp_view();
    canvas().invalidate(gf::Dirty::paint);
}
void Editor::canvas_control_action(int action) {
    if (!settings.canvas_controls) { return; }
    if (action >= 6 && action <= 9) {
        const double step = (*canvas_positions_[2]).value.read();
        if (action == 6) { canvas_position_.x -= step; }
        if (action == 7) { canvas_position_.x += step; }
        if (action == 8) { canvas_position_.y -= step; }
        if (action == 9) { canvas_position_.y += step; }
    } else {
        canvas_position_ = {(*canvas_positions_[0]).value.read(), (*canvas_positions_[1]).value.read()};
    }
    canvas_position_.x = std::clamp(canvas_position_.x, 0.0, static_cast<double>(std::max(0, document.image.width - 1)));
    canvas_position_.y = std::clamp(canvas_position_.y, 0.0, static_cast<double>(std::max(0, document.image.height - 1)));
    (*canvas_positions_[0]).value = canvas_position_.x;
    (*canvas_positions_[1]).value = canvas_position_.y;
    const gf::PointerButton button = canvas_control_stroke_ ? canvas_control_button_ :
        (*canvas_alt_).checked.read() ? gf::PointerButton::secondary : gf::PointerButton::primary;
    if (action == 0 || (action >= 6 && action <= 9)) {
        canvas_control_pointer(gf::PointerAction::move, button);
    } else if ((action == 1 || action == 2) && !canvas_control_stroke_) {
        const gf::PointerButton click = action == 2 ? gf::PointerButton::secondary : button;
        canvas_control_pointer(gf::PointerAction::down, click);
        canvas_control_pointer(gf::PointerAction::up, click);
    } else if (action == 3 && !canvas_control_stroke_) {
        canvas_control_button_ = button;
        canvas_control_pointer(gf::PointerAction::down, button);
        canvas_control_stroke_ = true;
    } else if (action == 4 || action == 5) {
        if (canvas_control_stroke_) {
            if (placing_shape_) { canvas_control_pointer(gf::PointerAction::down, canvas_control_button_); }
            canvas_control_pointer(gf::PointerAction::up, canvas_control_button_);
        }
        canvas_control_stroke_ = false;
        if (action == 5) { execute("undo"); }
    } else if (action == 10 && window()) {
        static_cast<void>((*window()).request_focus(canvas_));
    } else if (action == 11 && !canvas_control_stroke_) {
        rotate_view(0);
        refresh();
    }
    (*canvas_actions_[3]).selected = canvas_control_stroke_;
    canvas().invalidate(gf::Dirty::paint);
}
void Editor::canvas_control_clicked(gf::ButtonBase& button) {
    canvas_control_action(std::stoi(std::string(button.stable_id().value().substr(14))));
}
} // namespace paint::forms
