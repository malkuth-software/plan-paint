#include "forms/dialog.hpp"
#include "about_form.hpp"
#include "english_help_form.hpp"
#include "tool_size_form.hpp"
#include <gui_forms/components/business_card/business_card.hpp>
#include "localization.hpp"
#include "forms/interface_theme.hpp"
#include "forms/atlas.hpp"
#include "forms/display.hpp"
#include "forms/editor.hpp"
#include "forms/ribbon.hpp"
#if defined(__linux__)
#include "forms/linux_desktop.hpp"
#endif
#include <algorithm>
#include <cmath>
#include <gui_forms/delegate.hpp>
namespace paint::forms {
namespace gf = gui_forms;
namespace {
gf::Color ui_color(Color color) {
    return gf::Color::rgba(color.r, color.g, color.b, color.a);
}
} // namespace
ColorPlane::ColorPlane(gf::StableId id, std::weak_ptr<EditorDialog> dialog, bool hue_strip)
    : Control(std::move(id)), dialog_(std::move(dialog)), hue_strip_(hue_strip) {
    cursor = stxlib::Optional<gf::CursorKind>::of(gf::CursorKind::crosshair);
    accessible_name = hue_strip ? tr("hue", "Hue") : tr("saturation-and-value", "Saturation and value");
}
void ColorPlane::on_paint(gf::Painter& painter, gf::Rect) {
    std::shared_ptr<EditorDialog> dialog = dialog_.lock();
    if (!dialog) {
        return;
    }
    gf::Rect bounds = {0, 0, committed_arranged_bounds().width, committed_arranged_bounds().height};
    if ((*dialog).mosaic && !hue_strip_) {
        paint_mosaic(painter, *dialog, bounds);
        return;
    }
    // Paint and hit testing use the same conversion and centroid lookup.
    const double step = 2;
    for (double y = 0; y < bounds.height; y += step) {
        for (double x = 0; x < bounds.width; x += step) {
            const Color color =
                hue_strip_ ? picker_color((*dialog).picker_space,
                                          {(*dialog).mosaic ? std::round(y / bounds.height * 24) / 24
                                                            : y / bounds.height,
                                           1, (*dialog).picker_space == PickerSpace::OKHSL ? 0.65 : 1})
                           : (*dialog).plane_color((*dialog).hue, x / bounds.width, 1 - y / bounds.height);
            painter.fill_rect({x, y, std::min(step, bounds.width - x), std::min(step, bounds.height - y)},
                              ui_color(color));
        }
    }
    if (hue_strip_) {
        const double y = (*dialog).hue * bounds.height;
        painter.stroke_rect({0, y - 2, bounds.width, 4}, gf::Color::rgba(255, 255, 255), 2);
        painter.stroke_rect({0, y - 3, bounds.width, 6}, gf::Color::rgba(35, 50, 65), 1);
    } else {
        const double x = std::clamp((*dialog).saturation, 0.0, 1.0) * bounds.width,
                     y = (1 - (*dialog).value) * bounds.height;
        painter.stroke_rect({x - 4, y - 4, 8, 8}, gf::Color::rgba(255, 255, 255), 2);
        painter.stroke_rect({x - 5, y - 5, 10, 10}, gf::Color::rgba(40, 50, 60), 1);
    }
    painter.stroke_rect({0.5, 0.5, bounds.width - 1, bounds.height - 1}, gf::Color::rgba(132, 153, 176), 1);
}
void ColorPlane::on_detaching_from_window(gf::SurfaceRoot& owner) noexcept {
    if (mosaic_image_.value) {
        static_cast<void>(owner.remove_image(mosaic_image_));
    }
    mosaic_image_ = {};
    cached_mosaic_ = nullptr;
    Control::on_detaching_from_window(owner);
}
void ColorPlane::paint_mosaic(gf::Painter& painter, EditorDialog& dialog, gf::Rect bounds) {
    if (!window() || bounds.width <= 0 || bounds.height <= 0) {
        return;
    }
    const ColorMosaic& palette = dialog.color_mosaic(dialog.hue);
    const int width = std::clamp(static_cast<int>(std::ceil(bounds.width * 2)), 1, 1200),
              height = std::clamp(static_cast<int>(std::ceil(bounds.height * 2)), 1, 1200);
    if (cached_mosaic_ != &palette || mosaic_width_ != width || mosaic_height_ != height ||
        !mosaic_image_.value) {
        mosaic_cells_.resize(static_cast<std::size_t>(width) * height);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                mosaic_cells_[static_cast<std::size_t>(y) * width + x] =
                    static_cast<std::uint8_t>(palette.cell_at((x + 0.5) / width, 1 - (y + 0.5) / height));
            }
        }
        std::vector<std::byte> pixels(static_cast<std::size_t>(width) * height * 4);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const std::size_t index = static_cast<std::size_t>(y) * width + x;
                const std::uint8_t cell = mosaic_cells_[index];
                Color color = palette.colors()[cell];
                const bool boundary = (x > 0 && mosaic_cells_[index - 1] != cell) ||
                                      (y > 0 && mosaic_cells_[index - width] != cell);
                if (boundary) {
                    const int line = to_oklab(color).l < 0.48 ? 255 : 0;
                    color.r = static_cast<std::uint8_t>((color.r * 4 + line) / 5);
                    color.g = static_cast<std::uint8_t>((color.g * 4 + line) / 5);
                    color.b = static_cast<std::uint8_t>((color.b * 4 + line) / 5);
                }
                pixels[index * 4] = static_cast<std::byte>(color.b);
                pixels[index * 4 + 1] = static_cast<std::byte>(color.g);
                pixels[index * 4 + 2] = static_cast<std::byte>(color.r);
                pixels[index * 4 + 3] = std::byte{255};
            }
        }
        const gf::ImageLoadResult result =
            mosaic_image_.value ? (*window()).replace_bgra32_premultiplied(mosaic_image_, width, height,
                                                                           width * 4, pixels, *this)
                                : (*window()).load_bgra32_premultiplied(width, height, width * 4, pixels);
        if (!result) {
            return;
        }
        mosaic_image_ = result.image;
        cached_mosaic_ = &palette;
        mosaic_width_ = width;
        mosaic_height_ = height;
        invalidate(gf::Dirty::paint);
        selected_cell_ = 96;
    }
    painter.draw_image(mosaic_image_, bounds);
    const std::size_t selected = palette.cell_at(dialog.saturation, dialog.value);
    if (selected_cell_ != selected) {
        std::vector<std::uint8_t> mask(mosaic_cells_.size());
        for (std::size_t index = 0; index < mask.size(); ++index) {
            mask[index] = mosaic_cells_[index] == selected ? 1 : 0;
        }
        selected_contours_ = mask_contours(mask, width, height);
        selected_cell_ = selected;
    }
    const double scale_x = bounds.width / width, scale_y = bounds.height / height;
    for (std::size_t contour = 0; contour < selected_contours_.size(); ++contour) {
        const std::vector<Point>& loop = selected_contours_[contour];
        for (std::size_t index = 0; index < loop.size(); ++index) {
            const Point a = loop[index], b = loop[(index + 1) % loop.size()];
            const gf::Point first{a.x * scale_x, a.y * scale_y}, last{b.x * scale_x, b.y * scale_y};
            painter.draw_line(first, last, gf::Color::rgba(255, 255, 255), 2.5);
            painter.draw_line(first, last, gf::Color::rgba(30, 45, 60), 1);
        }
    }
    painter.stroke_rect({0.5, 0.5, bounds.width - 1, bounds.height - 1}, gf::Color::rgba(132, 153, 176), 1);
}
void ColorPlane::handle_pointer(gf::PointerEvent& event) {
    std::shared_ptr<EditorDialog> dialog = dialog_.lock();
    if (!dialog) {
        return;
    }
    if (event.action == gf::PointerAction::down && event.button == gf::PointerButton::primary) {
        set_pointer_capture(true);
    }
    if (has_pointer_capture() &&
        (event.action == gf::PointerAction::down || event.action == gf::PointerAction::move ||
         event.action == gf::PointerAction::up)) {
        gf::Point local = point_from_window(event.position);
        gf::Rect bounds = committed_arranged_bounds();
        double x = std::clamp(local.x / bounds.width, 0.0, 1.0),
               y = std::clamp(local.y / bounds.height, 0.0, 1.0);
        (*dialog).choose_hsv(hue_strip_ ? y : (*dialog).hue, hue_strip_ ? (*dialog).saturation : x,
                             hue_strip_ ? (*dialog).value : 1 - y);
        if (event.action == gf::PointerAction::up) {
            set_pointer_capture(false);
        }
        event.handled = true;
    }
}
void ColorPlane::on_mouse_down(gf::MouseEventArgs& arguments) {
    gf::PointerEvent event = gf::pointer_event_of(arguments);
    handle_pointer(event);
    arguments.handled = event.handled;
    Control::on_mouse_down(arguments);
}
void ColorPlane::on_mouse_up(gf::MouseEventArgs& arguments) {
    gf::PointerEvent event = gf::pointer_event_of(arguments);
    handle_pointer(event);
    arguments.handled = event.handled;
    Control::on_mouse_up(arguments);
}
void ColorPlane::on_mouse_move(gf::MouseEventArgs& arguments) {
    gf::PointerEvent event = gf::pointer_event_of(arguments);
    handle_pointer(event);
    arguments.handled = event.handled;
    Control::on_mouse_move(arguments);
}
void ColorPlane::on_mouse_wheel(gf::MouseEventArgs& arguments) {
    gf::PointerEvent event = gf::pointer_event_of(arguments);
    handle_pointer(event);
    arguments.handled = event.handled;
    Control::on_mouse_wheel(arguments);
}
EditorDialog::EditorDialog(gf::StableId id, std::weak_ptr<Editor> editor, EditorDialogKind kind,
                           bool secondary)
    : Control(std::move(id)), editor_(std::move(editor)), kind_(kind), secondary_(secondary) {}
void EditorDialog::put(gf::Control::Ptr control, gf::Rect bounds) {
    if ((*control).semantic_descriptor().name.empty() &&
        (std::dynamic_pointer_cast<gf::ComboBox>(control) || std::dynamic_pointer_cast<gf::TextBox>(control))) {
        double nearest = 1e30;
        std::string accessible;
        for (const std::shared_ptr<gf::Control>& candidate : controls_) {
            const std::shared_ptr<gf::Label> label = std::dynamic_pointer_cast<gf::Label>(candidate);
            if (!label) { continue; }
            const gf::Rect box = (*label).requested_bounds();
            const double distance = std::abs(box.y - bounds.y) + std::abs(box.x + box.width - bounds.x) * .1;
            if (box.x <= bounds.x && distance < nearest) { nearest = distance; accessible = (*label).text.read(); }
        }
        if (!accessible.empty()) { (*control).accessible_name = accessible; }
    }
    (*control).set_requested_bounds(bounds);
    controls_.push_back(control);
    add_child(control);
}
void EditorDialog::style_label(gf::Label& control, bool heading) {
    const gf::FontSpec font{gf::FontRole::control, heading ? 14.0 : 13.0,
                            static_cast<std::uint16_t>(heading ? 600 : 400), false, 0.05};
    control.font = stxlib::Optional<gf::FontSpec>::of(font);
    static_cast<void>(control.add_class("dialog-text"));
    if (current_language().right_to_left && kind_ != EditorDialogKind::english_help) {
        control.alignment = gf::HorizontalAlignment::end;
    }
}
void EditorDialog::label(const std::string& id, const std::string& text, gf::Rect bounds, bool heading) {
    std::shared_ptr<gf::Label> control = gf::make_control<gf::Label>(gf::StableId(id), text);
    style_label(*control, heading);
    put(control, bounds);
}
// Moves a form document's controls out of its root into the dialog, in
// document order, at their bounds in the dialog panel. A label is styled as
// label() styles one (the heading is `heading_id`), and with `translate` its
// text, a declared message's English (src/declared_messages.inc), is translated. The form's root is left
// empty; the caller keeps its typed members.
void EditorDialog::adopt_form(gf::Control& form, const std::string& heading_id, bool translate) {
    const std::vector<gf::Control::Ptr> children(form.children().begin(), form.children().end());
    for (const gf::Control::Ptr& child : children) {
        static_cast<void>(form.remove_child((*child).runtime_id()));
        const std::shared_ptr<gf::Label> text = std::dynamic_pointer_cast<gf::Label>(child);
        if (text) {
            style_label(*text, (*text).stable_id().value() == heading_id);
            if (translate) {
                (*text).text = tr_value((*text).text.read());
            }
        }
        put(child, (*child).requested_bounds());
    }
}
std::shared_ptr<gf::Button> EditorDialog::button(const std::string& id, const std::string& text,
                                                 gf::Rect bounds) {
    std::shared_ptr<gf::Button> control = gf::make_control<gf::Button>(gf::StableId(id), text);
    (*control).font = gf::FontSpec{gf::FontRole::control, 13, 400, false, 0.05};
    (*control).use_mnemonic = false;
    subscriptions_.push_back((*control).clicked().subscribe(
        *this, gf::Delegate<gf::ButtonBase&>::bind<EditorDialog, &EditorDialog::clicked>(*this)));
    put(control, bounds);
    return control;
}
std::shared_ptr<gf::NumericUpDown> EditorDialog::number(const std::string& id, gf::Rect bounds,
                                                        double minimum, double maximum, double value,
                                                        int decimals) {
    std::shared_ptr<gf::NumericUpDown> control = gf::make_control<gf::NumericUpDown>(gf::StableId(id));
    (*control).set_range(minimum, maximum);
    (*control).decimal_places = static_cast<std::uint8_t>(decimals);
    (*control).increment = decimals ? 0.01 : 1;
    (*control).value = value;
    std::string accessible = id;
    if (id == "color-lightness") { accessible = "OKLab lightness"; }
    else if (id == "color-a") { accessible = "OKLab a"; }
    else if (id == "color-b") { accessible = "OKLab b"; }
    else {
        double nearest = 1e30;
        for (const std::shared_ptr<gf::Control>& candidate : controls_) {
            const std::shared_ptr<gf::Label> label = std::dynamic_pointer_cast<gf::Label>(candidate);
            if (!label) { continue; }
            const gf::Rect box = (*label).requested_bounds();
            const double distance = std::abs(box.y - bounds.y) + std::abs(box.x + box.width - bounds.x) * .1;
            if (box.x <= bounds.x && distance < nearest) { nearest = distance; accessible = (*label).text.read(); }
        }
    }
    (*control).accessible_name = accessible;
    put(control, bounds);
    return control;
}
void EditorDialog::initialize_control_tree() {
    std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor) {
        return;
    }
    if (kind_ == EditorDialogKind::icon_batch) {
        initialize_icon_batch();
        return;
    }
    if (kind_ == EditorDialogKind::icon_palette) {
        initialize_icon_palette();
        return;
    }
    if (kind_ == EditorDialogKind::icon_states) {
        initialize_icon_states();
        return;
    }
    if (kind_ == EditorDialogKind::numeric_transform) {
        initialize_numeric_transform();
        return;
    }
    if (kind_ == EditorDialogKind::icon_effects) {
        initialize_icon_effects();
        return;
    }
    if (kind_ == EditorDialogKind::alpha_tools) {
        initialize_alpha_tools();
        return;
    }
    if (kind_ == EditorDialogKind::toolbar_strip) { initialize_toolbar_strip(); return; }
    if (kind_ == EditorDialogKind::icon_validation) { initialize_icon_validation(); return; }
    if (kind_ == EditorDialogKind::icon_sheet) {
        initialize_icon_sheet();
        return;
    }
    if (kind_ == EditorDialogKind::icon_export) {
        initialize_icon_export();
        return;
    }
    if (kind_ == EditorDialogKind::asset_browser) {
        initialize_asset_browser();
        return;
    }
    if (kind_ == EditorDialogKind::about) {
        panel_ = {0, 0, 590, 565};
        const std::shared_ptr<AboutForm> form = AboutForm::make();
        adopt_form(*form, "about-version", true);
        (*(*form).about_version).text = "Plan Paint " RAINSTAR_VERSION;
        for (const gf::Control::Ptr& control : controls_) {
            const std::shared_ptr<gf::Label> text = std::dynamic_pointer_cast<gf::Label>(control);
            if (text) {
                (*text).text_wrapping = gf::TextWrapping::word;
            }
        }
        std::shared_ptr<gf::Button> close = button("dialog-ok", tr("close", "Close"), {480, panel_.height - 41, 90, 28});
        (*close).default_button = true;
        return;
    }
    if (kind_ == EditorDialogKind::english_help) {
        panel_ = {0, 0, 470, 245};
        // Never translated: this dialog is the way back to English.
        const std::shared_ptr<EnglishHelpForm> form = EnglishHelpForm::make();
        adopt_form(*form, "english-help-question", false);
        (*(*form).english_help_instructions).text_wrapping = gf::TextWrapping::word;
    } else if (kind_ == EditorDialogKind::dither) {
        initialize_dither();
    } else if (kind_ == EditorDialogKind::tool_size) {
        panel_ = {0, 0, 360, 210};
        const std::shared_ptr<ToolSizeForm> form = ToolSizeForm::make();
        adopt_form(*form, "", true);
        width_ = (*form).custom_tool_size;
        (*width_).set_range(1, 1024);
        (*width_).decimal_places = 0;
        (*width_).increment = 1;
        (*width_).value = (*editor).document.ink.size;
        (*width_).accessible_name = (*(*form).custom_tool_size_label).text.read();
    } else if (kind_ == EditorDialogKind::carpet) {
        initialize_carpet();
    } else if (kind_ == EditorDialogKind::color || kind_ == EditorDialogKind::gradient_color) {
        panel_ = {0, 0, 660, 540};
        original_ = secondary_ ? (*editor).document.ink.secondary : (*editor).document.ink.primary;
        if (kind_ == EditorDialogKind::gradient_color) {
            original_ = (*editor).fill_gradient.stops[(*editor).gradient_stop].color;
        }
        primary_tab_ = button("dialog-color1", tr("primary", "Primary"), {18, 48, 90, 28});
        secondary_tab_ = button("dialog-color2", tr("alt", "Alt"), {112, 48, 90, 28});
        if (kind_ == EditorDialogKind::gradient_color) {
            (*primary_tab_).text = tr("stop-color", "Stop color");
            (*primary_tab_).enabled = false;
            (*secondary_tab_).visible = false;
        }
        label("custom-colors-label", tr("custom-colors", "Custom colors"), {20, 91, 245, 22}, true);
        for (int i = 0; i < 30; ++i) {
            std::shared_ptr<SwatchButton> swatch = gf::make_control<SwatchButton>(
                gf::StableId("dialog-custom-" + std::to_string(i)), "",
                i == 29 ? Color{255, 255, 255, 0}
                        : (*editor).custom_colors.colors[static_cast<std::size_t>(i)]);
            (*swatch).accessible_name = i == 29 ? tr("transparency", "Transparency") : tr("custom-color", "Custom color ") + std::to_string(i + 1);
            subscriptions_.push_back((*swatch).clicked().subscribe(
                *this, gf::Delegate<gf::ButtonBase&>::bind<EditorDialog, &EditorDialog::clicked>(*this)));
            put(swatch, {18 + (i % 10) * 25.0, 120 + (i / 10) * 31.0, 24, 29});
            custom_.push_back(swatch);
        }
        button("dialog-add-custom", tr("add-to-custom-colors", "Add to custom colors"), {20, 224, 245, 30});
        label("original-label", tr("original", "Original"), {20, 368, 118, 23});
        label("new-label", tr("new", "New"), {150, 368, 118, 23});
        old_ = gf::make_control<SwatchButton>(gf::StableId("dialog-original"), "", original_);
        preview_ = gf::make_control<SwatchButton>(gf::StableId("dialog-preview"), "", original_);
        put(old_, {20, 397, 115, 50});
        put(preview_, {150, 397, 115, 50});
        subscriptions_.push_back((*old_).clicked().subscribe(
            *this, gf::Delegate<gf::ButtonBase&>::bind<EditorDialog, &EditorDialog::clicked>(*this)));
        rgb_tab_ = button("color-space-rgb", "RGB", {296, 48, 84, 28});
        okhsl_tab_ = button("color-space-okhsl", "OKHSL", {382, 48, 84, 28});
        (*rgb_tab_).selected = true;
        mosaic_ = gf::make_control<gf::CheckBox>(gf::StableId("color-mosaic"), tr("mosaic-96-colors-per-hue", "Mosaic (96 colors per hue)"));
        put(mosaic_, {296, 457, 300, 26});
        subscriptions_.push_back((*mosaic_).clicked().subscribe(
            *this, gf::Delegate<gf::ButtonBase&>::bind<EditorDialog, &EditorDialog::clicked>(*this)));
        plane_ = gf::make_control<ColorPlane>(
            gf::StableId("color-plane"), std::static_pointer_cast<EditorDialog>(shared_from_this()), false);
        hue_strip_ = gf::make_control<ColorPlane>(
            gf::StableId("hue-strip"), std::static_pointer_cast<EditorDialog>(shared_from_this()), true);
        put(plane_, {296, 91, 290, 224});
        put(hue_strip_, {602, 91, 24, 224});
        const char* names[] = {"Red", "Green", "Blue", "Alpha"};
        const char* field_ids[] = {"color-red", "color-green", "color-blue", "color-alpha"};
        std::shared_ptr<gf::NumericUpDown>* fields[] = {&red_, &green_, &blue_, &alpha_};
        for (int i = 0; i < 4; ++i) {
            label("channel-label-" + std::to_string(i), tr_value(names[i]), {296 + i * 84.0, 325, 78, 20});
            *fields[i] = number(std::string(field_ids[i]), {296 + i * 84.0, 348, 77, 28}, 0, 255, 0);
            (**fields[i]).accessible_name = tr_value(names[i]);
            subscriptions_.push_back(
                (**fields[i])
                    .value_changed()
                    .subscribe(*this,
                               gf::Delegate<double>::bind<EditorDialog, &EditorDialog::rgb_changed>(*this)));
        }
        label("hex-label", tr("hex", "Hex"), {296, 387, 42, 25});
        hex_ = gf::make_control<gf::TextBox>(gf::StableId("color-hex"));
        (*hex_).accessible_name = tr("hex", "Hex");
        put(hex_, {340, 386, 122, 28});
        subscriptions_.push_back((*hex_).text_changed().subscribe(
            *this, gf::Delegate<const std::string&>::bind<EditorDialog, &EditorDialog::hex_changed>(*this)));
        label("oklab-label", "OKLab", {296, 424, 60, 23});
        light_ = number("color-lightness", {360, 422, 82, 28}, 0, 1, 0, 3);
        a_ = number("color-a", {450, 422, 82, 28}, -0.5, 0.5, 0, 3);
        b_ = number("color-b", {540, 422, 82, 28}, -0.5, 0.5, 0, 3);
        for (const std::shared_ptr<gf::NumericUpDown>& field : {light_, a_, b_}) {
            subscriptions_.push_back((*field).value_changed().subscribe(
                *this, gf::Delegate<double>::bind<EditorDialog, &EditorDialog::lab_changed>(*this)));
        }
        set_color(original_);
    } else if (kind_ == EditorDialogKind::settings) {
        panel_ = {0, 0, 770, 510};
        label("settings-language-label", tr("language", "Language"), {530, 58, 216, 28}, true);
        language_ = gf::make_control<gf::ComboBox>(gf::StableId("settings-language"));
        (*language_).accessible_name = tr("language", "Language");
        (*language_).maximum_drop_down_items = 64;
        (*language_).drop_down_width = 300;
        (*language_).items.append(tr("use-system-language", "Use system language"));
        std::size_t language_index = 0;
        const std::vector<LanguageInfo>& choices = available_languages();
        for (std::size_t index = 0; index < choices.size(); ++index) {
            (*language_).items.append(choices[index].name);
            if (choices[index].tag == (*editor).settings.language) { language_index = index + 1; }
        }
        (*language_).selected_index = stxlib::Optional<std::size_t>::of(language_index);
        put(language_, {530, 96, 216, 32});
        label("settings-language-hint", tr("language-changes-take-effect-after-restarting", "Language changes take effect after restarting Plan Paint."), {530, 143, 216, 88});
        (*std::static_pointer_cast<gf::Label>(controls_.back())).text_wrapping = gf::TextWrapping::word;
        label("settings-accessibility-label", tr("accessibility", "Accessibility"), {530, 248, 216, 28}, true);
        canvas_controls_ = gf::make_control<gf::CheckBox>(gf::StableId("settings-canvas-controls"), tr("canvas-controls", "Canvas controls"));
        (*canvas_controls_).checked = (*editor).settings.canvas_controls;
        put(canvas_controls_, {530, 286, 216, 32});
        label("settings-accessibility-hint", tr("use-canvas-controls-to-position-the", "Use canvas controls to position the drawing cursor and draw without dragging."), {530, 334, 216, 105});
        (*std::static_pointer_cast<gf::Label>(controls_.back())).text_wrapping = gf::TextWrapping::word;
        // Read-only: the business card's gesture (D held, a right-click on
        // its vendor name) is the only switch, on and off.
        if (gf::diagnostic_overlay()) {
            label("settings-invalidation-overlay", tr("diagnostic-overlay-on", "Diagnostic overlay: on"),
                  {530, 446, 216, 52});
            (*std::static_pointer_cast<gf::Label>(controls_.back())).text_wrapping = gf::TextWrapping::word;
        }
        label("settings-scroll-label", tr("scroll-distance", "Scroll distance"), {24, 58, 220, 28});
        atlas_numbers_.push_back(
            number("settings-scroll", {280, 57, 180, 30}, 0.1, 100, (*editor).settings.scroll_distance, 1));
        label("settings-background-label", tr("canvas-surround", "Canvas surround"), {24, 96, 220, 28});
        background_ = gf::make_control<gf::ComboBox>(gf::StableId("settings-background"));
        for (int index = 0; index < canvas_backing_count; ++index) {
            (*background_).items.append(tr_value(canvas_backing_name(static_cast<CanvasBacking>(index))));
        }
        (*background_).selected_index = stxlib::Optional<std::size_t>::of(static_cast<std::size_t>((*editor).settings.canvas_backing));
        put(background_, {230, 96, 230, 30});
        label("settings-alpha-label", tr("transparency-display", "Transparency display"), {24, 134, 200, 28});
        alpha_background_ = gf::make_control<gf::ComboBox>(gf::StableId("settings-alpha-background"));
        (*alpha_background_).items.append(tr("checkerboard", "Checkerboard"));
        (*alpha_background_).items.append(tr("solid-color", "Solid color"));
        (*alpha_background_).selected_index = stxlib::Optional<std::size_t>::of((*editor).settings.solid_transparency ? 1 : 0);
        put(alpha_background_, {230, 134, 230, 30});
        label("settings-alpha-color-label", tr("solid-color-hex", "Solid color (hex)"), {24, 172, 200, 28});
        alpha_background_color_ = gf::make_control<gf::TextBox>(gf::StableId("settings-alpha-color"));
        (*alpha_background_color_).text = to_hex((*editor).settings.transparency_color);
        (*alpha_background_color_).accessible_name = tr("transparency-background-color-hex-rgb", "Transparency background color, hex RGB");
        put(alpha_background_color_, {230, 172, 230, 30});
        label("settings-shape-label", tr("lines-and-shapes", "Lines and shapes"), {24, 210, 200, 28});
        shape_gesture_ = gf::make_control<gf::ComboBox>(gf::StableId("settings-shape-gesture"));
        (*shape_gesture_).items.append(tr("click-move-click", "Click, move, click"));
        (*shape_gesture_).items.append(tr("click-hold-release", "Click, hold, release"));
        (*shape_gesture_).selected_index = stxlib::Optional<std::size_t>::of((*editor).settings.drag_shapes ? 1 : 0);
        put(shape_gesture_, {230, 210, 230, 30});
        rotate_view_ = gf::make_control<gf::CheckBox>(gf::StableId("settings-rotate-view"),
                                                      tr("enable-canvas-rotation-handle", "Enable canvas rotation handle"));
        (*rotate_view_).checked = (*editor).settings.rotate_view;
        put(rotate_view_, {24, 248, 430, 30});
        label("settings-theme-label", tr("interface-color", "Interface color"), {24, 288, 180, 28});
        theme_hue_ = gf::make_control<gf::TrackBar>(gf::StableId("settings-theme-hue"));
        (*theme_hue_).set_range(0, 359);
        (*theme_hue_).small_change = 1;
        (*theme_hue_).large_change = 30;
        (*theme_hue_).value = (*editor).settings.interface_hue;
        (*theme_hue_).accessible_name = tr("interface-hue-0-to-359-degrees", "Interface hue, 0 to 359 degrees; royal blue is 220");
        put(theme_hue_, {230, 288, 270, 28});
        subscriptions_.push_back((*theme_hue_).value_changed().subscribe(
            *this, gf::Delegate<double>::bind<EditorDialog, &EditorDialog::theme_changed>(*this)));
        recovery_enabled_ = gf::make_control<gf::CheckBox>(gf::StableId("settings-recovery"), tr("keep-crash-recovery-snapshots", "Keep crash recovery snapshots"));
        (*recovery_enabled_).checked = (*editor).settings.recovery_enabled;
        put(recovery_enabled_, {24, 334, 450, 28});
        label("settings-recovery-time-label", tr("save-a-snapshot-every-seconds", "Save a snapshot every (seconds)"), {24, 372, 290, 28});
        recovery_seconds_ = number("settings-recovery-seconds", {350, 372, 150, 30}, 15, 600,
                                   (*editor).settings.recovery_seconds);
        label("settings-recovery-hint", tr("separate-copies-your-original-file-stays", "Separate copies; your original file stays untouched."), {24, 410, 480, 24});
    } else if (kind_ == EditorDialogKind::properties) {
        panel_ = {0, 0, 460, 345};
        Document& document = (*editor).document;
        label("properties-info",
              tr("rgba-image", "RGBA image · ") + std::to_string(document.image.width) + " × " +
                  std::to_string(document.image.height) + tr("pixels-fragment", " pixels"),
              {24, 50, 410, 26});
        label("properties-width-label", tr("canvas-width", "Canvas width"), {24, 95, 200, 28});
        label("properties-height-label", tr("canvas-height", "Canvas height"), {24, 131, 200, 28});
        label("properties-quality-label", tr("jpeg-quality", "JPEG quality"), {24, 167, 200, 28});
        atlas_numbers_.push_back(
            number("properties-width", {242, 94, 186, 30}, 1, 32768, document.image.width));
        atlas_numbers_.push_back(
            number("properties-height", {242, 130, 186, 30}, 1, 32768, document.image.height));
        atlas_numbers_.push_back(
            number("properties-quality", {242, 166, 186, 30}, 1, 100, (*editor).jpeg_quality));
        scale_ = gf::make_control<gf::CheckBox>(gf::StableId("properties-monochrome"),
                                                tr("convert-to-black-and-white", "Convert to black and white"));
        put(scale_, {24, 210, 410, 28});
#if defined(__linux__)
    } else if (kind_ == EditorDialogKind::linux_print || kind_ == EditorDialogKind::linux_page_setup) {
        panel_ = {0, 0, 580, 390};
        const LinuxPrintSettings& settings = linux_print_settings();
        label("paper-hint", tr("paper-size-and-margins-in-millimetres", "Paper size and margins in millimetres. The image is centered to fit."),
              {20, 45, 540, 28});
        label("paper-width-label", tr("width", "Width"), {20, 90, 140, 28});
        label("paper-height-label", tr("height", "Height"), {20, 130, 140, 28});
        label("paper-margin-label", tr("margin", "Margin"), {20, 170, 140, 28});
        atlas_numbers_.push_back(number("paper-width", {170, 90, 140, 30}, 25, 2000, settings.width_mm, 1));
        atlas_numbers_.push_back(
            number("paper-height", {170, 130, 140, 30}, 25, 2000, settings.height_mm, 1));
        atlas_numbers_.push_back(number("paper-margin", {170, 170, 140, 30}, 0, 200, settings.margin_mm, 1));
        button("paper-a4", tr("a4", "A4"), {350, 90, 90, 30});
        button("paper-letter", tr("letter", "Letter"), {450, 90, 90, 30});
        button("paper-rotate", tr("swap-orientation", "Swap orientation"), {350, 130, 190, 30});
        if (kind_ == EditorDialogKind::linux_print) {
            label("printer-label", tr("printer", "Printer"), {20, 214, 140, 28});
            printer_ = gf::make_control<gf::ComboBox>(gf::StableId("print-printer"));
            std::vector<std::string> names;
            try {
                names = linux_printers();
            } catch (const std::exception&) {
            }
            names.insert(names.begin(), tr("default-printer", "Default printer"));
            std::size_t selected = 0;
            for (std::size_t i = 1; i < names.size(); ++i) {
                if (names[i] == settings.printer) {
                    selected = i;
                }
            }
            (*printer_).items = std::move(names);
            (*printer_).selected_index = stxlib::Optional<std::size_t>::of(selected);
            put(printer_, {170, 214, 370, 30});
            label("copies-label", tr("copies", "Copies"), {20, 258, 140, 28});
            atlas_numbers_.push_back(number("print-copies", {170, 258, 140, 30}, 1, 999, settings.copies));
            label("printer-hint", tr("blank-uses-the-cups-default-printer", "Blank uses the CUPS default printer."), {320, 258, 230, 28});
        }
#endif
    } else if (kind_ == EditorDialogKind::print_preview) {
        panel_ = {0, 0, 860, 650};
        label("print-preview-hint", tr("fit-preview-use-page-setup-to", "Fit preview. Use Page setup to choose the paper and orientation."),
              {22, 47, 810, 28});
        button("preview-print", tr("print-ellipsis", "Print…"), {22, 87, 124, 30});
        button("preview-page-setup", tr("page-setup-ellipsis", "Page setup…"), {156, 87, 144, 30});
        std::shared_ptr<gf::RasterCanvas> preview =
            gf::make_control<gf::RasterCanvas>(gf::StableId("print-preview-image"));
        (*preview).canvas_background = gf::Color::rgba(255, 255, 255);
        (*preview).transparency_grid = false;
        Image image = (*editor).document.output_image();
        publish_image(image, *preview);
        double zoom = std::min(776.0 / image.width, 392.0 / image.height);
        (*preview).set_view(zoom, {-(816.0 / zoom - image.width) / 2, -(432.0 / zoom - image.height) / 2});
        put(preview, {22, 133, 816, 432});
    } else if (kind_ == EditorDialogKind::atlas_gallery) {
        panel_ = {0, 0, 1030, 630};
        std::shared_ptr<AtlasPanel> gallery =
            gf::make_control<AtlasPanel>(gf::StableId("atlas-gallery-panel"), editor_, true);
        put(gallery, {15, 48, 1000, 492});
        (*gallery).synchronize();
    } else if (kind_ == EditorDialogKind::atlas_grid) {
        panel_ = {0, 0, 490, 420};
        const AtlasGrid& grid = (*editor).document.atlas.grid;
        label("atlas-grid-hint", tr("split-the-whole-image-into-equal", "Split the whole image into equal-sized frames."), {24, 49, 440, 26});
        const std::string ids[] = {
            tr("columns", "Columns"),         tr("rows", "Rows"), tr("horizontal-margin", "Horizontal margin"), tr("vertical-margin", "Vertical margin"), tr("horizontal-spacing", "Horizontal spacing"),
            tr("vertical-spacing", "Vertical spacing")};
        int values[] = {grid.columns,  grid.rows,      grid.margin_x,
                        grid.margin_y, grid.spacing_x, grid.spacing_y};
        for (int i = 0; i < 6; ++i) {
            label("atlas-label-" + std::to_string(i), ids[i], {24, 89 + i * 34.0, 218, 28});
            std::shared_ptr<gf::NumericUpDown> field =
                number("atlas-" + std::to_string(i), {252, 88 + i * 34.0, 206, 28}, i < 2 ? 1 : 0,
                       i < 2 ? 4096 : 32768, values[i]);
            (*field).accessible_name = ids[i];
            atlas_numbers_.push_back(field);
            subscriptions_.push_back((*field).value_changed().subscribe(
                *this, gf::Delegate<double>::bind<EditorDialog, &EditorDialog::atlas_changed>(*this)));
        }
    } else if (kind_ == EditorDialogKind::icon_sizes || kind_ == EditorDialogKind::cursor_sizes) {
        panel_ = {0, 0, 780, 510};
        label("icon-hint",
              tr("source-current-image", "Source: current image") + " · " + std::to_string((*editor).document.image.width) + " × " +
                  std::to_string((*editor).document.image.height),
              {20, 44, 380, 26});
        const int sizes[] = {16, 24, 32, 48, 64, 96, 128, 256};
        for (int i = 0; i < 8; ++i) {
            std::shared_ptr<gf::CheckBox> field =
                gf::make_control<gf::CheckBox>(gf::StableId("icon-size-" + std::to_string(sizes[i])),
                                               std::to_string(sizes[i]) + " × " + std::to_string(sizes[i]));
            (*field).checked = sizes[i] == 16 || sizes[i] == 32 || sizes[i] == 48 || sizes[i] == 256;
            put(field, {20 + (i % 4) * 95.0, 76 + (i / 4) * 28.0, 90, 26});
            icon_sizes_.push_back(field);
            subscriptions_.push_back((*field).clicked().subscribe(
                *this,
                gf::Delegate<gf::ButtonBase&>::bind<EditorDialog, &EditorDialog::icon_size_clicked>(*this)));
        }
        label("icon-policy-label", tr("existing-images", "Existing images"), {20, 140, 112, 28});
        icon_policy_ = gf::make_control<gf::ComboBox>(gf::StableId("icon-size-policy"));
        (*icon_policy_).accessible_name = tr("existing-images", "Existing images");
        (*icon_policy_).items.append(tr("add-missing-sizes-keep-existing-images", "Add missing sizes; keep existing images"));
        (*icon_policy_).items.append(tr("choose-replacements-individually", "Choose replacements individually"));
        (*icon_policy_).items.append(tr("exact-profile-remove-unchecked-sizes", "Exact profile; remove unchecked sizes"));
        (*icon_policy_).selected_index = stxlib::Optional<std::size_t>::of(0);
        put(icon_policy_, {136, 138, 264, 28});
        subscriptions_.push_back(
            (*icon_policy_)
                .selected_index_changed()
                .subscribe(*this, gf::Delegate<stxlib::Optional<std::size_t>>::bind<
                                      EditorDialog, &EditorDialog::icon_policy_changed>(*this)));
        label("icon-policy-hint",
              tr("choose-a-target-to-set-its", "Choose a target to set its source and depth. Check each replacement explicitly."),
              {20, 176, 380, 38});
        (*std::static_pointer_cast<gf::Label>(controls_.back())).text_wrapping = gf::TextWrapping::word;
        icon_plan_ = gf::make_control<gf::Label>(gf::StableId("icon-size-plan"));
        (*icon_plan_).text_wrapping = gf::TextWrapping::word;
        put(icon_plan_, {20, 216, 380, 26});
        icon_manifest_ = gf::make_control<gf::TextBox>(gf::StableId("icon-size-manifest"));
        (*icon_manifest_).multiline = true;
        (*icon_manifest_).auto_scroll = true;
        (*icon_manifest_).read_only = true;
        (*icon_manifest_).accessible_name = tr("changes-to-icon-images", "Changes to icon images");
        put(icon_manifest_, {20, 246, 380, 78});
        initialize_icon_targets();
    } else if (kind_ == EditorDialogKind::hotspot) {
        panel_ = {0, 0, 430, 286};
        const Document& document = (*editor).document;
        const IconFrame& frame = document.atlas.icons[document.atlas.active];
        label("hotspot-hint", tr("the-hotspot-is-the-pixel-used", "The hotspot is the pixel used as the cursor's click point."),
              {20, 47, 390, 26});
        label("hotspot-x-label", "X", {25, 94, 30, 28});
        label("hotspot-y-label", "Y", {222, 94, 30, 28});
        atlas_numbers_.push_back(
            number("hotspot-x", {59, 92, 134, 30}, 0, document.image.width - 1, frame.hotspot_x));
        atlas_numbers_.push_back(
            number("hotspot-y", {256, 92, 134, 30}, 0, document.image.height - 1, frame.hotspot_y));
        button("hotspot-pick", tr("pick-on-canvas", "Pick on canvas"), {25, 143, 170, 30});
    } else {
        panel_ = {0, 0, 450, 500};
        Document& document = (*editor).document;
        original_width_ = document.selection.active ? document.selection.image.width : document.image.width;
        original_height_ =
            document.selection.active ? document.selection.image.height : document.image.height;
        label("resize-target", document.selection.active ? tr("resize-selected-content", "Resize selected content") : tr("resize-the-picture", "Resize the picture"),
              {24, 53, 390, 25}, true);
        percent_tab_ = button("resize-percent", tr("percentage", "Percentage"), {24, 91, 116, 28});
        pixel_tab_ = button("resize-pixels", tr("pixels", "Pixels"), {146, 91, 86, 28});
        (*pixel_tab_).selected = true;
        label("width-label", tr("horizontal", "Horizontal"), {24, 136, 104, 28});
        label("height-label", tr("vertical", "Vertical"), {24, 174, 104, 28});
        width_ = number("resize-width", {148, 135, 176, 30}, 1, 32768, original_width_);
        height_ = number("resize-height", {148, 173, 176, 30}, 1, 32768, original_height_);
        subscriptions_.push_back((*width_).value_changed().subscribe(
            *this, gf::Delegate<double>::bind<EditorDialog, &EditorDialog::width_changed>(*this)));
        subscriptions_.push_back((*height_).value_changed().subscribe(
            *this, gf::Delegate<double>::bind<EditorDialog, &EditorDialog::height_changed>(*this)));
        lock_ = gf::make_control<gf::CheckBox>(gf::StableId("resize-lock"), tr("maintain-aspect-ratio", "Maintain aspect ratio"));
        (*lock_).checked = true;
        put(lock_, {24, 214, 360, 25});
        scale_ = gf::make_control<gf::CheckBox>(gf::StableId("resize-scale"), tr("scale-artwork-conv", "Scale artwork (CONV*)"));
        (*scale_).checked = true;
        put(scale_, {24, 242, 360, 25});
        label("resize-hint", tr("turn-scaling-off-to-change-the", "Turn scaling off to change the canvas boundary."), {24, 269, 394, 22});
        label("skew-label", tr("skew-degrees", "Skew (degrees)"), {24, 308, 390, 24}, true);
        label("skew-horizontal-label", tr("horizontal", "Horizontal"), {24, 341, 112, 28});
        label("skew-vertical-label", tr("vertical", "Vertical"), {24, 377, 112, 28});
        skew_horizontal_ = number("skew-horizontal", {148, 340, 176, 30}, -80, 80, 0, 1);
        skew_vertical_ = number("skew-vertical", {148, 376, 176, 30}, -80, 80, 0, 1);
    }
    error_ = gf::make_control<gf::Label>(gf::StableId("dialog-error"));
    (*error_).font = stxlib::Optional<gf::FontSpec>::of(gf::FontSpec{gf::FontRole::control, 12, 400, false});
    // The error line is slate dialog text, in the signal colour while it
    // reports a problem (the package's .dialog-text.problem).
    static_cast<void>((*error_).add_class("dialog-text"));
    static_cast<void>((*error_).add_class("problem"));
    (*error_).text_wrapping = gf::TextWrapping::word;
    put(error_,
        {20,
         panel_.height -
             ((kind_ == EditorDialogKind::color || kind_ == EditorDialogKind::gradient_color) ? 74 : 86),
         panel_.width - 40,
         (kind_ == EditorDialogKind::color || kind_ == EditorDialogKind::gradient_color) ? 25.0 : 36.0});
    std::shared_ptr<gf::Button> ok = button(
        "dialog-ok",
        kind_ == EditorDialogKind::english_help                                                ? "OK"
        : kind_ == EditorDialogKind::atlas_gallery || kind_ == EditorDialogKind::print_preview ? tr("close", "Close")
        : kind_ == EditorDialogKind::linux_print                                               ? tr("print", "Print")
        : kind_ == EditorDialogKind::icon_sizes || kind_ == EditorDialogKind::cursor_sizes ? tr("generate", "Generate")
                                                                                           : tr("ok", "OK"),
        {panel_.width - 212, panel_.height - 41, 90, 28});
    (*ok).default_button = true;
    if (kind_ == EditorDialogKind::atlas_grid) {
        atlas_changed(0);
    }
    if (icon_policy_) {
        refresh_icon_plan();
    }
    if (kind_ != EditorDialogKind::atlas_gallery && kind_ != EditorDialogKind::print_preview) {
        button("dialog-cancel", kind_ == EditorDialogKind::english_help ? "Cancel" : tr("cancel", "Cancel"), {panel_.width - 110, panel_.height - 41, 90, 28});
    }
}
void EditorDialog::set_windowed(bool windowed) {
    windowed_ = windowed;
    invalidate(gf::Dirty::layout | gf::Dirty::paint);
}
gf::Size EditorDialog::window_client_size() const {
    const gf::Size size{panel_.width, std::max(1.0, panel_.height - title_band)};
    return size;
}
void EditorDialog::arrange(gf::Rect bounds) {
    if (attached_window()) {
        gf::Size client = (*attached_window()).client_size();
        bounds = {0, 0, client.width, client.height};
    }
    arrange_self(bounds);
    if (windowed_) {
        // In its own window the panel's title band lies above the client
        // area: the window's title bar stands in for it.
        panel_.x = 0;
        panel_.y = -title_band;
    } else {
        panel_.x = std::floor((bounds.width - panel_.width) / 2);
        panel_.y = std::floor((bounds.height - panel_.height) / 2);
    }
    for (std::size_t i = 0; i < controls_.size(); ++i) {
        gf::Rect position = (*controls_[i]).requested_bounds();
        position.x += panel_.x;
        position.y += panel_.y;
        set_child_layout(controls_[i], position);
    }
}
void EditorDialog::on_paint(gf::Painter& painter, gf::Rect) {
    gf::Rect bounds = committed_arranged_bounds();
    if (windowed_) {
        painter.fill_rect({0, 0, bounds.width, bounds.height}, interface_color(*this, gf::Color::rgba(244, 247, 250)));
    } else {
        painter.fill_rect({0, 0, bounds.width, bounds.height}, interface_color(*this, gf::Color::rgba(33, 51, 73, 48)));
        painter.draw_box_shadow(panel_, 3, {0, 7}, 22, 0, interface_color(*this, gf::Color::rgba(20, 35, 53, 80)));
        painter.fill_rounded_rect(panel_, 3, interface_color(*this, gf::Color::rgba(244, 247, 250)));
        painter.fill_rect({panel_.x + 1, panel_.y + 1, panel_.width - 2, 35}, interface_color(*this, gf::Color::rgba(215, 230, 247)));
        painter.stroke_rounded_rect(panel_, 3, interface_color(*this, gf::Color::rgba(126, 150, 178)), 1);
        painter.draw_text_utf8({panel_.x + 16, panel_.y + 24}, title(),
                               {gf::FontRole::control, 15, 600, false, 0.08},
                               interface_color(*this, gf::Color::rgba(35, 60, 86)));
    }
    painter.draw_line({panel_.x + 1, panel_.y + panel_.height - 53},
                      {panel_.x + panel_.width - 1, panel_.y + panel_.height - 53},
                      interface_color(*this, gf::Color::rgba(205, 217, 231)), 1);
    if (kind_ == EditorDialogKind::settings) {
        for (int i = 0; i < 270; ++i) {
            const Color color = picker_color(PickerSpace::RGB, {i / 269.0, 0.65, 0.85});
            painter.fill_rect({panel_.x + 230 + i, panel_.y + 318, 1, 5},
                              gf::Color::rgba(color.r, color.g, color.b));
        }
    }
}
int EditorDialog::interface_hue() const {
    std::shared_ptr<Editor> editor = editor_.lock();
    return editor ? ((*editor).preview_interface_hue >= 0 ? (*editor).preview_interface_hue : (*editor).settings.interface_hue) : 220;
}
void EditorDialog::theme_changed(double hue) {
    std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor) { return; }
    (*editor).preview_interface_hue = static_cast<int>(std::round(hue));
    (*editor).interface_themes.apply(*editor, (*editor).preview_interface_hue);
    (*editor).interface_themes.apply(*this, (*editor).preview_interface_hue);
    (*editor).invalidate(gf::Dirty::paint);
    invalidate(gf::Dirty::paint);
    for (const std::shared_ptr<gf::Control>& child : (*editor).children()) { (*child).invalidate(gf::Dirty::paint); }
}
void EditorDialog::on_mouse_down(gf::MouseEventArgs& arguments) {
    Control::on_mouse_down(arguments);
    arguments.handled = true;
}
void EditorDialog::on_mouse_up(gf::MouseEventArgs& arguments) {
    Control::on_mouse_up(arguments);
    arguments.handled = true;
}
void EditorDialog::on_mouse_move(gf::MouseEventArgs& arguments) {
    Control::on_mouse_move(arguments);
    arguments.handled = true;
}
void EditorDialog::on_mouse_wheel(gf::MouseEventArgs& arguments) {
    Control::on_mouse_wheel(arguments);
    arguments.handled = true;
}
void EditorDialog::on_key_preview(gf::KeyEvent& event) {
    if (event.action != gf::KeyAction::down) {
        return;
    }
    if (kind_ == EditorDialogKind::atlas_gallery &&
        (event.physical_key == gf::PhysicalKey::left || event.physical_key == gf::PhysicalKey::right)) {
        std::shared_ptr<Editor> editor = editor_.lock();
        if (editor) {
            (*editor).execute(event.physical_key == gf::PhysicalKey::left ? "atlas-previous" : "atlas-next");
        }
        event.handled = true;
        return;
    }
    if (event.physical_key == gf::PhysicalKey::escape) {
        std::shared_ptr<Editor> editor = editor_.lock();
        if (editor) {
            (*editor).close_editor_dialog();
        }
        event.handled = true;
    } else if (event.physical_key == gf::PhysicalKey::enter) {
        if (kind_ == EditorDialogKind::icon_batch || kind_ == EditorDialogKind::icon_export || kind_ == EditorDialogKind::icon_validation || kind_ == EditorDialogKind::toolbar_strip || kind_ == EditorDialogKind::icon_sheet ||
            kind_ == EditorDialogKind::asset_browser || kind_ == EditorDialogKind::alpha_tools ||
            kind_ == EditorDialogKind::icon_palette || kind_ == EditorDialogKind::icon_states || kind_ == EditorDialogKind::numeric_transform || kind_ == EditorDialogKind::icon_effects) {
            return; // The focused command owns Enter; never run a disk job implicitly.
        }
        accept();
        event.handled = true;
    }
}
gf::SemanticDescriptor EditorDialog::semantic_descriptor() const {
    gf::SemanticDescriptor result = Control::semantic_descriptor();
    result.role = gf::SemanticRole::group;
    result.name = title();
    return result;
}
std::string EditorDialog::title() const {
    switch (kind_) {
    case EditorDialogKind::english_help:
        return "Help! English!";
    case EditorDialogKind::dither:
        return tr("dither-posterize", "Dither / posterize");
    case EditorDialogKind::tool_size:
        return tr("tool-size", "Tool size");
    case EditorDialogKind::carpet:
        return tr("carpet-generator", "Carpet generator");
    case EditorDialogKind::about:
        return tr("about-plan-paint", "About Plan Paint");
    case EditorDialogKind::gradient_color:
        return tr("gradient-stop-color", "Gradient stop color");
    case EditorDialogKind::color:
        return tr("edit-colors-title", "Edit Colors");
    case EditorDialogKind::resize:
        return tr("resize", "Resize");
    case EditorDialogKind::atlas_grid:
        return tr("sprite-sheet-grid", "Sprite sheet grid");
    case EditorDialogKind::icon_sizes:
        return tr("icon-sizes", "Icon sizes");
    case EditorDialogKind::cursor_sizes:
        return tr("cursor-sizes", "Cursor sizes");
    case EditorDialogKind::hotspot:
        return tr("cursor-hotspot", "Cursor hotspot");
    case EditorDialogKind::atlas_gallery:
        return tr("atlas-frames", "Atlas frames");
    case EditorDialogKind::toolbar_strip:
        return tr("toolbar-strip", "Toolbar strip");
    case EditorDialogKind::icon_validation:
        return tr("icon-validation", "Icon validation");
    case EditorDialogKind::icon_sheet:
        return tr("compare-contact-sheet", "Compare / contact sheet");
    case EditorDialogKind::icon_export:
        return tr("export-representations", "Export representations");
    case EditorDialogKind::icon_batch:
        return tr("batch-production", "Batch production");
    case EditorDialogKind::icon_palette:
        return tr("palette-conversion", "Palette conversion");
    case EditorDialogKind::icon_states:
        return tr("icon-state-variants", "Icon state variants");
    case EditorDialogKind::numeric_transform:
        return tr("transform", "Transform");
    case EditorDialogKind::icon_effects:
        return tr("effects", "Effects");
    case EditorDialogKind::alpha_tools:
        return tr("alpha-tools", "Alpha tools");
    case EditorDialogKind::asset_browser:
        return tr("browse-assets", "Browse assets");
    case EditorDialogKind::settings:
        return tr("settings", "Settings");
    case EditorDialogKind::properties:
        return tr("image-properties", "Image properties");
    case EditorDialogKind::print_preview:
        return tr("print-preview", "Print preview");
    case EditorDialogKind::linux_print:
        return tr("print", "Print");
    case EditorDialogKind::linux_page_setup:
        return tr("page-setup", "Page setup");
    }
    return "";
}
std::vector<int> EditorDialog::chosen_icon_sizes() const {
    const int values[] = {16, 24, 32, 48, 64, 96, 128, 256};
    std::vector<int> sizes;
    for (std::size_t index = 0; index < icon_sizes_.size(); ++index) {
        if ((*icon_sizes_[index]).checked.read()) {
            sizes.push_back(values[index]);
        }
    }
    return sizes;
}
void EditorDialog::icon_size_clicked(gf::ButtonBase&) {
    refresh_icon_plan();
}
void EditorDialog::icon_policy_changed(stxlib::Optional<std::size_t>) {
    refresh_icon_plan();
}
void EditorDialog::atlas_changed(double) {
    if (!error_ || atlas_numbers_.size() != 6) {
        return;
    }
    std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor) {
        return;
    }
    try {
        AtlasGrid grid;
        grid.columns = static_cast<int>((*atlas_numbers_[0]).value.read());
        grid.rows = static_cast<int>((*atlas_numbers_[1]).value.read());
        grid.margin_x = static_cast<int>((*atlas_numbers_[2]).value.read());
        grid.margin_y = static_cast<int>((*atlas_numbers_[3]).value.read());
        grid.spacing_x = static_cast<int>((*atlas_numbers_[4]).value.read());
        grid.spacing_y = static_cast<int>((*atlas_numbers_[5]).value.read());
        const Document& document = (*editor).document;
        const Image& sheet = document.atlas.kind == AtlasKind::Sheet ? document.atlas.sheet : document.image;
        Rect frame = grid.frame(sheet, 0);
        int unused_x =
            sheet.width - 2 * grid.margin_x - (grid.columns - 1) * grid.spacing_x - grid.columns * frame.w;
        int unused_y =
            sheet.height - 2 * grid.margin_y - (grid.rows - 1) * grid.spacing_y - grid.rows * frame.h;
        (*error_).text = std::to_string(grid.columns * grid.rows) + tr("frames", " frames · ") + std::to_string(frame.w) +
                           " × " + std::to_string(frame.h) + tr("pixels-unused-right-bottom", " pixels · unused right/bottom: ") +
                           std::to_string(unused_x) + "/" + std::to_string(unused_y) + tr("px", " px");
        static_cast<void>((*error_).remove_class("problem"));
    } catch (const std::exception& exception) {
        (*error_).text = exception.what();
        static_cast<void>((*error_).add_class("problem"));
    }
}
const ColorMosaic& EditorDialog::color_mosaic(double hue) const {
    const int band = (static_cast<int>(std::lround(hue * 24)) % 24 + 24) % 24;
    const std::size_t index = static_cast<std::size_t>(band + (picker_space == PickerSpace::OKHSL ? 24 : 0));
    if (!mosaics_[index]) {
        mosaics_[index] = std::make_unique<ColorMosaic>(picker_space, band / 24.0);
    }
    return *mosaics_[index];
}
Color EditorDialog::plane_color(double h, double s, double level) const {
    if (mosaic) {
        h = std::round(h * 24) / 24;
    }
    const Color color = picker_color(picker_space, {h, s, level});
    if (mosaic) {
        const ColorMosaic& palette = color_mosaic(h);
        return palette.colors()[palette.cell_at(s, level)];
    }
    return color;
}
void EditorDialog::color_space_changed(PickerSpace space) {
    picker_space = space;
    (*rgb_tab_).selected = space == PickerSpace::RGB;
    (*okhsl_tab_).selected = space == PickerSpace::OKHSL;
    set_color(color_);
}
void EditorDialog::choose_hsv(double h, double s, double v) {
    hue = mosaic ? std::round(h * 24) / 24 : h;
    hue -= std::floor(hue);
    saturation = s;
    value = v;
    Color color = plane_color(hue, s, v);
    if (mosaic) {
        const ColorMosaic& palette = color_mosaic(hue);
        const ColorCoordinates chosen = palette.coordinates(palette.cell_at(s, v));
        saturation = chosen.saturation;
        value = chosen.level;
    }
    color.a = color_.a;
    set_color(color, false);
}
void EditorDialog::set_color(Color color, bool update_hsv) {
    color_ = color;
    synchronizing_ = true;
    if (update_hsv) {
        const ColorCoordinates coordinates = picker_coordinates(picker_space, color);
        hue = coordinates.hue;
        saturation = coordinates.saturation;
        value = coordinates.level;
    }
    (*red_).value = color.r;
    (*green_).value = color.g;
    (*blue_).value = color.b;
    (*alpha_).value = color.a;
    (*hex_).text = to_hex(color);
    Lab lab = to_oklab(color);
    (*light_).value = lab.l;
    (*a_).value = lab.a;
    (*b_).value = lab.b;
    (*preview_).set_color(color);
    (*old_).set_color(original_);
    (*plane_).invalidate(gf::Dirty::paint);
    (*hue_strip_).invalidate(gf::Dirty::paint);
    (*primary_tab_).selected = !secondary_;
    (*secondary_tab_).selected = secondary_;
    synchronizing_ = false;
}
void EditorDialog::rgb_changed(double) {
    if (synchronizing_) {
        return;
    }
    set_color({static_cast<std::uint8_t>((*red_).value.read()), static_cast<std::uint8_t>((*green_).value.read()),
               static_cast<std::uint8_t>((*blue_).value.read()), static_cast<std::uint8_t>((*alpha_).value.read())});
}
void EditorDialog::lab_changed(double) {
    if (synchronizing_) {
        return;
    }
    Color color = from_oklab({(*light_).value.read(), (*a_).value.read(), (*b_).value.read()});
    color.a = color_.a;
    set_color(color);
}
void EditorDialog::hex_changed(const std::string& text) {
    if (synchronizing_) {
        return;
    }
    Color color;
    if (from_hex(text, color)) {
        color.a = color_.a;
        set_color(color);
    }
}
void EditorDialog::width_changed(double value) {
    if (synchronizing_ || !(*lock_).checked.read()) {
        return;
    }
    synchronizing_ = true;
    double intended = percent_ ? value : std::round(value * original_height_ / original_width_);
    double bounded = std::clamp(intended, 1.0, 32768.0);
    (*height_).value = bounded;
    if (bounded != intended) {
        (*width_).value = percent_ ? bounded : std::round(bounded * original_width_ / original_height_);
    }
    synchronizing_ = false;
}
void EditorDialog::height_changed(double value) {
    if (synchronizing_ || !(*lock_).checked.read()) {
        return;
    }
    synchronizing_ = true;
    double intended = percent_ ? value : std::round(value * original_width_ / original_height_);
    double bounded = std::clamp(intended, 1.0, 32768.0);
    (*width_).value = bounded;
    if (bounded != intended) {
        (*height_).value = percent_ ? bounded : std::round(bounded * original_height_ / original_width_);
    }
    synchronizing_ = false;
}
void EditorDialog::clicked(gf::ButtonBase& control) {
    std::string id(control.stable_id().value());
    if (id == "carpet-hillshade" || id == "carpet-seed") {
        if (id == "carpet-seed") {
            ++carpet_.seed;
        }
        carpet_changed(0);
        return;
    }
    if (id == "paper-a4" || id == "paper-letter" || id == "paper-rotate") {
        const double width = (*atlas_numbers_[0]).value.read();
        const double height = (*atlas_numbers_[1]).value.read();
        (*atlas_numbers_[0]).value = id == "paper-a4" ? 210 : id == "paper-letter" ? 215.9 : height;
        (*atlas_numbers_[1]).value = id == "paper-a4" ? 297 : id == "paper-letter" ? 279.4 : width;
        return;
    }
    if (id == "preview-print" || id == "preview-page-setup") {
        std::shared_ptr<Editor> editor = editor_.lock();
        if (editor) {
            (*editor).execute(id == "preview-print" ? "print" : "page-setup");
        }
        return;
    }
    if (id == "hotspot-pick") {
        std::shared_ptr<Editor> editor = editor_.lock();
        if (editor) {
            (*editor).pick_hotspot = true;
            (*editor).close_editor_dialog();
        }
        return;
    }
    std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor) {
        return;
    }
    try {
        if (id == "color-space-rgb" || id == "color-space-okhsl") {
            color_space_changed(id == "color-space-rgb" ? PickerSpace::RGB : PickerSpace::OKHSL);
            return;
        }
        if (id == "color-mosaic") {
            mosaic = (*mosaic_).checked.read();
            choose_hsv(hue, saturation, value);
            return;
        }
        if (id == "dialog-cancel") {
            (*editor).close_editor_dialog();
            return;
        }
        if (id == "dialog-ok") {
            accept();
            return;
        }
        if (kind_ != EditorDialogKind::gradient_color && (id == "dialog-color1" || id == "dialog-color2")) {
            secondary_ = id == "dialog-color2";
            original_ = secondary_ ? (*editor).document.ink.secondary : (*editor).document.ink.primary;
            set_color(original_);
        }
        if (id.starts_with("dialog-basic-")) {
            set_color(ribbon_color(std::stoi(id.substr(13))));
        }
        if (id.starts_with("dialog-custom-")) {
            const int slot = std::stoi(id.substr(14));
            if (slot == 29) {
                set_color({255, 255, 255, 0});
            } else {
                custom_slot_ = slot;
                set_color((*editor).custom_colors.colors[static_cast<std::size_t>(custom_slot_)]);
            }
        }
        if (id == "dialog-original") {
            set_color(original_);
        }
        if (id == "dialog-add-custom") {
            (*editor).custom_colors.store(custom_slot_, color_);
            (*custom_[static_cast<std::size_t>(custom_slot_)]).set_color(color_);
            custom_slot_ = (custom_slot_ + 1) % 29;
        }
        if (id == "resize-percent" || id == "resize-pixels") {
            percent_ = id == "resize-percent";
            synchronizing_ = true;
            (*width_).value = percent_ ? 100 : original_width_;
            (*height_).value = percent_ ? 100 : original_height_;
            (*percent_tab_).selected = percent_;
            (*pixel_tab_).selected = !percent_;
            synchronizing_ = false;
        }
    } catch (const std::exception& exception) {
        (*error_).text = exception.what();
    }
}
void EditorDialog::accept() {
    std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor) {
        return;
    }
    if (kind_ == EditorDialogKind::about) {
        (*editor).close_editor_dialog();
        return;
    }
    try {
        if (kind_ == EditorDialogKind::dither) {
            accept_dither();
            return;
        }
        if (kind_ == EditorDialogKind::carpet) {
            if (carpet_image_.pixels.empty() || !(*(*attached_window()).find("dialog-ok")).enabled.read()) {
                return;
            }
            (*editor).carpet_parameters = carpet_;
            (*editor).carpet_tile = carpet_image_;
            (*editor).brush_family = BrushFamily::Carpet;
            (*editor).document.ink.size = std::max(24, (*editor).document.ink.size);
            (*editor).close_editor_dialog();
            (*editor).refresh();
            return;
        }

        if (kind_ == EditorDialogKind::color || kind_ == EditorDialogKind::gradient_color) {
            Color parsed;
            if (!from_hex(std::string((*hex_).text.read()), parsed)) {
                (*error_).text = tr("enter-a-six-digit-hex-color", "Enter a six-digit hex color, such as #4F81BD.");
                return;
            }
            if (kind_ == EditorDialogKind::gradient_color) {
                (*editor).fill_gradient.stops[(*editor).gradient_stop].color = color_;
                (*editor).close_editor_dialog();
                (*editor).refresh();
                return;
            }
            Color& target = secondary_ ? (*editor).document.ink.secondary : (*editor).document.ink.primary;
            target = color_;
            Ink& material = secondary_ ? (*editor).document.alt_ink : (*editor).document.ink;
            if (material.pattern == Pattern::None) {
                select_pattern(material, Pattern::Solid);
            }
            (*editor).document.sync_curve();
            (*editor).document.sync_path();
        } else if (kind_ == EditorDialogKind::tool_size) {
            (*editor).document.ink.size = static_cast<int>((*width_).value.read());
        } else if (kind_ == EditorDialogKind::english_help) {
            EditorSettings settings = (*editor).settings;
            settings.language = "en-us";
            (*editor).settings = settings;
            (*editor).close_editor_dialog();
            (*editor).persist_settings();
        } else if (kind_ == EditorDialogKind::settings) {
            EditorSettings settings = (*editor).settings;
            settings.scroll_distance = (*atlas_numbers_[0]).value.read();
            const std::size_t language_index = (*language_).selected_index.read().value_or(0);
            settings.language = language_index > 0 && language_index <= available_languages().size()
                ? available_languages()[language_index - 1].tag : "system";
            settings.canvas_controls = (*canvas_controls_).checked.read();
            settings.interface_hue = static_cast<int>(std::round((*theme_hue_).value.read()));
            settings.recovery_enabled = (*recovery_enabled_).checked.read();
            settings.recovery_seconds = static_cast<int>((*recovery_seconds_).value.read());
            (*editor).recovery_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(settings.recovery_seconds);
            settings.drag_shapes = (*shape_gesture_).selected_index.read().value_or(0) == 1;
            settings.rotate_view = (*rotate_view_).checked.read();
            settings.canvas_backing = static_cast<CanvasBacking>((*background_).selected_index.read().value_or(0));
            settings.solid_transparency = (*alpha_background_).selected_index.read().value_or(0) == 1;
            if (!from_hex(std::string((*alpha_background_color_).text.read()), settings.transparency_color)) {
                throw std::runtime_error(tr("enter-the-transparency-color-as-hex", "Enter the transparency color as hex, such as #FF80C0."));
            }
            settings.transparency_color.a = 255;
            if ((*editor).settings.canvas_controls && !settings.canvas_controls) { (*editor).canvas_control_action(4); }
            (*editor).settings = settings;
            // A new surround renders on the canvas's worker; the dialog
            // closes at once, the canvas showing the plain colour meanwhile.
            (*editor).canvas().request_backing();
            if (!settings.rotate_view) {
                (*editor).rotate_view(0);
            }
            (*editor).close_editor_dialog();
            // Saved after they apply: a settings file that cannot be written
            // is reported and leaves the new settings in force.
            (*editor).persist_settings();
        } else if (kind_ == EditorDialogKind::properties) {
            Document& document = (*editor).document;
            int width = static_cast<int>((*atlas_numbers_[0]).value.read());
            int height = static_cast<int>((*atlas_numbers_[1]).value.read());
            if (width != document.image.width || height != document.image.height) {
                document.resize(width, height, false);
            } else if ((*scale_).checked.read()) {
                document.checkpoint();
            }
            if ((*scale_).checked.read()) {
                for (std::size_t i = 0; i < document.image.pixels.size(); ++i) {
                    Color& pixel = document.image.pixels[i];
                    unsigned brightness = 54U * pixel.r + 183U * pixel.g + 19U * pixel.b;
                    std::uint8_t value = brightness >= 128U * 256U ? 255 : 0;
                    pixel.r = pixel.g = pixel.b = value;
                }
            }
            (*editor).jpeg_quality = static_cast<int>((*atlas_numbers_[2]).value.read());
#if defined(__linux__)
        } else if (kind_ == EditorDialogKind::linux_print || kind_ == EditorDialogKind::linux_page_setup) {
            LinuxPrintSettings settings = linux_print_settings();
            settings.width_mm = (*atlas_numbers_[0]).value.read();
            settings.height_mm = (*atlas_numbers_[1]).value.read();
            settings.margin_mm = (*atlas_numbers_[2]).value.read();
            if (2 * settings.margin_mm >= std::min(settings.width_mm, settings.height_mm)) {
                throw std::runtime_error(tr("the-margins-must-leave-room-for", "The margins must leave room for the picture."));
            }
            if (kind_ == EditorDialogKind::linux_print) {
                settings.printer = (*printer_).selected_index.read().value_or(0) == 0
                                       ? ""
                                       : std::string((*printer_).selected_text());
                settings.copies = static_cast<int>((*atlas_numbers_[3]).value.read());
                linux_print_image((*editor).document.output_image(), settings);
            }
            linux_print_settings() = settings;
#endif
        } else if (kind_ == EditorDialogKind::print_preview) {
            // Preview is read-only.
        } else if (kind_ == EditorDialogKind::atlas_gallery) {
            // Frame selection is immediate; closing the gallery changes no pixels.
        } else if (kind_ == EditorDialogKind::atlas_grid) {
            AtlasGrid grid;
            grid.columns = static_cast<int>((*atlas_numbers_[0]).value.read());
            grid.rows = static_cast<int>((*atlas_numbers_[1]).value.read());
            grid.margin_x = static_cast<int>((*atlas_numbers_[2]).value.read());
            grid.margin_y = static_cast<int>((*atlas_numbers_[3]).value.read());
            grid.spacing_x = static_cast<int>((*atlas_numbers_[4]).value.read());
            grid.spacing_y = static_cast<int>((*atlas_numbers_[5]).value.read());
            (*editor).document.configure_atlas(grid);
        } else if (kind_ == EditorDialogKind::icon_sizes || kind_ == EditorDialogKind::cursor_sizes) {
            apply_icon_targets();
        } else if (kind_ == EditorDialogKind::hotspot) {
            (*editor).document.set_hotspot(static_cast<int>((*atlas_numbers_[0]).value.read()),
                                           static_cast<int>((*atlas_numbers_[1]).value.read()));
        } else {
            double width = (*width_).value.read() * (percent_ ? original_width_ / 100.0 : 1);
            double height = (*height_).value.read() * (percent_ ? original_height_ / 100.0 : 1);
            if (width < 1 || height < 1 || width > 32768 || height > 32768) {
                (*error_).text = tr("choose-dimensions-between-1-and-32768", "Choose dimensions between 1 and 32768 pixels.");
                return;
            }
            if ((*skew_horizontal_).value.read() != 0 || (*skew_vertical_).value.read() != 0) {
                (*editor).request_skew(static_cast<int>(std::round(width)),
                                       static_cast<int>(std::round(height)), (*scale_).checked.read(),
                                       (*skew_horizontal_).value.read(), (*skew_vertical_).value.read());
            } else {
                (*editor).document.resize(static_cast<int>(std::round(width)),
                                          static_cast<int>(std::round(height)), (*scale_).checked.read());
            }
        }
        if (!(*editor).pending_save_path.empty()) {
            if (!(*editor).save_path((*editor).pending_save_path)) { return; }
        }
        (*editor).refresh();
        (*editor).complete_deferred_save();
    } catch (const std::exception& exception) {
        (*error_).text = exception.what();
    }
}
} // namespace paint::forms
