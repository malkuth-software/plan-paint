#include "forms/display.hpp"
#include "forms/editor.hpp"
#include "localization.hpp"
#include <stdexcept>

namespace paint::forms {
namespace gf = gui_forms;
void EditorDialog::initialize_batch_stamp() {
    const std::size_t first = controls_.size();
    batch_stamp_path_ = gf::make_control<gf::TextBox>(gf::StableId("batch-stamp-path"));
    (*batch_stamp_path_).accessible_name = tr("stamp-image", "Stamp image…");
    put(batch_stamp_path_, {260, 84, 325, 28});
    const std::shared_ptr<gf::Button> browse =
        button("batch-stamp-browse", tr("stamp-image", "Stamp image…"), {595, 84, 145, 28});
    subscriptions_.push_back((*browse).clicked().subscribe(
        *this, gf::Delegate<gf::ButtonBase&>::bind<EditorDialog, &EditorDialog::batch_clicked>(*this)));
    batch_stamp_anchor_ = gf::make_control<gf::ComboBox>(gf::StableId("batch-stamp-anchor"));
    (*batch_stamp_anchor_).accessible_name = tr("anchor", "Anchor");
    (*batch_stamp_anchor_)
        .items = std::vector<std::string>{tr("top-left", "Top left"), tr("top-center", "Top center"), tr("top-right", "Top right"), tr("middle-left", "Middle left"), tr("center", "Center"),
                    tr("middle-right", "Middle right"), tr("bottom-left", "Bottom left"), tr("bottom-center", "Bottom center"), tr("bottom-right", "Bottom right")};
    (*batch_stamp_anchor_).selected_index = stxlib::Optional<std::size_t>::of(4);
    put(batch_stamp_anchor_, {260, 120, 150, 28});
    batch_stamp_order_ = gf::make_control<gf::ComboBox>(gf::StableId("batch-stamp-order"));
    (*batch_stamp_order_).accessible_name = tr("stamp", "Stamp");
    (*batch_stamp_order_).items = {tr("foreground", "Foreground"), tr("background", "Background")};
    (*batch_stamp_order_).selected_index = stxlib::Optional<std::size_t>::of(0);
    put(batch_stamp_order_, {420, 120, 150, 28});
    batch_stamp_scale_ = gf::make_control<gf::ComboBox>(gf::StableId("batch-stamp-scale"));
    (*batch_stamp_scale_).accessible_name = tr("scale", "Scale");
    (*batch_stamp_scale_).items = {tr("original-size", "Original size"), tr("fit-image", "Fit image")};
    (*batch_stamp_scale_).selected_index = stxlib::Optional<std::size_t>::of(0);
    put(batch_stamp_scale_, {580, 120, 160, 28});
    label("batch-stamp-x-label", "X · px", {260, 152, 110, 24});
    label("batch-stamp-y-label", "Y · px", {380, 152, 110, 24});
    label("batch-stamp-percent-label", tr("scale", "Scale") + " %", {500, 152, 110, 24});
    label("batch-stamp-opacity-label", tr("opacity-percent", "Opacity %"), {620, 152, 120, 24});
    batch_stamp_x_ = number("batch-stamp-x", {260, 178, 110, 28}, -8192, 8192, 0);
    batch_stamp_y_ = number("batch-stamp-y", {380, 178, 110, 28}, -8192, 8192, 0);
    batch_stamp_percent_ = number("batch-stamp-percent", {500, 178, 110, 28}, 1, 800, 100);
    batch_stamp_opacity_ = number("batch-stamp-opacity", {620, 178, 120, 28}, 0, 100, 100);
    (*batch_stamp_x_).accessible_name = "X · px";
    (*batch_stamp_y_).accessible_name = "Y · px";
    (*batch_stamp_percent_).accessible_name = tr("scale", "Scale") + " %";
    (*batch_stamp_opacity_).accessible_name = tr("opacity-percent", "Opacity %");
    batch_stamp_flatten_ = gf::make_control<gf::CheckBox>(gf::StableId("batch-stamp-flatten"), tr("opaque", "Opaque"));
    put(batch_stamp_flatten_, {260, 212, 115, 28});
    label("batch-stamp-matte-label", tr("matte-rgb", "Matte RGB"), {385, 212, 130, 28});
    batch_stamp_matte_ = gf::make_control<gf::TextBox>(gf::StableId("batch-stamp-matte"));
    (*batch_stamp_matte_).accessible_name = tr("matte-rgb", "Matte RGB");
    (*batch_stamp_matte_).text = "#FFFFFF";
    put(batch_stamp_matte_, {525, 212, 215, 28});
    label("batch-stamp-before-label", tr("original", "Original") + " #1", {20, 106, 105, 22});
    label("batch-stamp-after-label", tr("preview", "Preview") + " #1", {135, 106, 105, 22});
    batch_stamp_before_ = gf::make_control<gf::RasterCanvas>(gf::StableId("batch-stamp-before"));
    batch_stamp_after_ = gf::make_control<gf::RasterCanvas>(gf::StableId("batch-stamp-after"));
    (*batch_stamp_before_).accessible_name = tr("original", "Original") + " #1";
    (*batch_stamp_after_).accessible_name = tr("preview", "Preview") + " #1";
    put(batch_stamp_before_, {20, 130, 105, 58});
    put(batch_stamp_after_, {135, 130, 105, 58});
    batch_stamp_controls_.assign(controls_.begin() + first, controls_.end());
    batch_settings_.insert(batch_settings_.end(), batch_stamp_controls_.begin(), batch_stamp_controls_.end());
    for (const std::shared_ptr<gf::ComboBox>& control :
         {batch_stamp_anchor_, batch_stamp_order_, batch_stamp_scale_}) {
        subscriptions_.push_back((*control).selected_index_changed().subscribe(
            *this,
            gf::Delegate<stxlib::Optional<std::size_t>>::bind<EditorDialog, &EditorDialog::batch_choice_changed>(
                *this)));
    }
    for (const std::shared_ptr<gf::NumericUpDown>& control :
         {batch_stamp_x_, batch_stamp_y_, batch_stamp_percent_, batch_stamp_opacity_}) {
        subscriptions_.push_back((*control).value_changed().subscribe(
            *this, gf::Delegate<double>::bind<EditorDialog, &EditorDialog::batch_number_changed>(*this)));
    }
    for (const std::shared_ptr<gf::TextBox>& control : {batch_stamp_path_, batch_stamp_matte_}) {
        subscriptions_.push_back((*control).text_changed().subscribe(
            *this,
            gf::Delegate<const std::string&>::bind<EditorDialog, &EditorDialog::batch_text_changed>(*this)));
    }
    subscriptions_.push_back(
        (*batch_stamp_flatten_)
            .checked_changed()
            .subscribe(*this, gf::Delegate<bool>::bind<EditorDialog, &EditorDialog::batch_checked>(*this)));
}
void EditorDialog::read_batch_stamp(IconBatchSettings& settings) const {
    settings.stamp_path = (*batch_stamp_path_).text.read();
    settings.stamp.anchor = static_cast<int>((*batch_stamp_anchor_).selected_index.read().value_or(4));
    settings.stamp.behind = (*batch_stamp_order_).selected_index.read().value_or(0) == 1;
    settings.stamp.scale = (*batch_stamp_scale_).selected_index.read().value_or(0) == 0 ? IconStampScale::Natural
                                                                                   : IconStampScale::Fit;
    settings.stamp.offset_x = static_cast<int>((*batch_stamp_x_).value.read());
    settings.stamp.offset_y = static_cast<int>((*batch_stamp_y_).value.read());
    settings.stamp.percent = (*batch_stamp_percent_).value.read();
    settings.stamp.opacity = (*batch_stamp_opacity_).value.read();
    settings.stamp.flatten = (*batch_stamp_flatten_).checked.read();
    if (settings.stamp.flatten &&
        !from_hex(std::string((*batch_stamp_matte_).text.read()), settings.stamp.matte)) {
        throw std::runtime_error(tr("enter-a-matte-color-as-rrggbb", "Enter a matte color as #RRGGBB."));
    }
}
void EditorDialog::show_batch_stamp(const IconBatchPlan& plan) {
    (*batch_stamp_before_).clear_bitmap();
    (*batch_stamp_after_).clear_bitmap();
    if (plan.preview_before.width > 0 && plan.preview_after.width > 0) {
        IconFrame before, after;
        before.image = plan.preview_before;
        after.image = plan.preview_after;
        publish_image(render_asset_preview(before, 105, 58), *batch_stamp_before_);
        publish_image(render_asset_preview(after, 105, 58), *batch_stamp_after_);
    }
}
} // namespace paint::forms
