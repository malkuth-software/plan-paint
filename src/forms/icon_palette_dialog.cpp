#include "forms/display.hpp"
#include "forms/editor.hpp"
#include "icon_palette.hpp"
#include "localization.hpp"
#include <algorithm>
#include <sstream>
namespace paint::forms {
namespace gf = gui_forms;
void EditorDialog::initialize_icon_palette() {
    panel_ = {0, 0, 780, 510};
    const std::shared_ptr<Editor> editor = editor_.lock();
    Document& document = (*editor).document;
    document.sync_atlas();
    palette_source_ = document.atlas.icons[document.atlas.active];
    palette_revision_ = document.revision;
    palette_epoch_ = document.atlas_epoch;
    palette_current_ = document.atlas.active;
    label("palette-mode-label", tr("operation", "Operation"), {20, 48, 150, 28});
    palette_mode_ = gf::make_control<gf::ComboBox>(gf::StableId("palette-mode"));
    (*palette_mode_).accessible_name = tr("operation", "Operation");
    (*palette_mode_).items = {tr("palette-conversion", "Palette conversion"), tr("palette-entries", "Palette entries"), tr("shared-palette", "Shared palette")};
    (*palette_mode_).selected_index = stxlib::Optional<std::size_t>::of(has_icon_palette(palette_source_) ? 1 : 0);
    put(palette_mode_, {180, 48, 580, 28});
    const std::size_t first_conversion = controls_.size();
    label("palette-depth-label", tr("color-depth", "Color depth"), {20, 88, 150, 28});
    palette_depth_ = gf::make_control<gf::ComboBox>(gf::StableId("palette-depth"));
    (*palette_depth_).accessible_name = tr("color-depth", "Color depth");
    (*palette_depth_).items = {"1 bpp · 2", "4 bpp · 16", "8 bpp · 256"};
    (*palette_depth_).selected_index = stxlib::Optional<std::size_t>::of(1);
    put(palette_depth_, {180, 88, 195, 28});
    label("palette-dither-label", tr("dithering", "Dithering"), {405, 88, 150, 28});
    palette_dither_ = gf::make_control<gf::ComboBox>(gf::StableId("palette-dither"));
    (*palette_dither_).accessible_name = tr("dithering", "Dithering");
    (*palette_dither_).items = {tr("none", "None"), "Floyd–Steinberg"};
    (*palette_dither_).selected_index = stxlib::Optional<std::size_t>::of(0);
    put(palette_dither_, {565, 88, 195, 28});
    label("palette-threshold-label", tr("alpha-threshold", "Alpha threshold"), {20, 128, 150, 28});
    palette_threshold_ = number("palette-threshold", {180, 128, 195, 28}, 1, 255, 128);
    label("palette-matte-label", tr("matte-rgb", "Matte RGB"), {405, 128, 150, 28});
    palette_matte_ = gf::make_control<gf::TextBox>(gf::StableId("palette-matte"));
    (*palette_matte_).accessible_name = tr("matte-rgb", "Matte RGB");
    (*palette_matte_).text = "#FFFFFF";
    put(palette_matte_, {565, 128, 195, 28});
    palette_conversion_controls_.assign(controls_.begin() + first_conversion, controls_.end());
    const std::size_t first_entry = controls_.size();
    label("palette-entry-label", tr("palette-entries", "Palette entries"), {20, 88, 150, 28});
    palette_entry_ = gf::make_control<gf::ComboBox>(gf::StableId("palette-entry"));
    (*palette_entry_).accessible_name = tr("palette-entries", "Palette entries");
    std::vector<std::string> entries;
    if (has_icon_palette(palette_source_)) {
        const std::vector<Color>& palette = (*palette_source_.source).palette;
        for (std::size_t i = 0; i < palette.size(); ++i) {
            entries.push_back(std::to_string(i) + " · " + to_hex(palette[i]));
        }
    }
    (*palette_entry_).items = entries;
    if (!entries.empty()) {
        (*palette_entry_).selected_index = stxlib::Optional<std::size_t>::of(0);
    }
    put(palette_entry_, {180, 88, 195, 28});
    label("palette-rgb-label", "RGB", {405, 88, 150, 28});
    palette_rgb_ = gf::make_control<gf::TextBox>(gf::StableId("palette-rgb"));
    (*palette_rgb_).accessible_name = "RGB";
    (*palette_rgb_).text = entries.empty() ? "#000000" : to_hex((*palette_source_.source).palette[0]);
    put(palette_rgb_, {565, 88, 195, 28});
    palette_primary_ =
        button("palette-primary", tr("primary", "Primary") + " · " + tr("index-paint", "Index paint"), {20, 128, 355, 28});
    palette_alt_ = button("palette-alt", tr("alt", "Alt") + " · " + tr("index-paint", "Index paint"), {405, 128, 355, 28});
    palette_entry_controls_.assign(controls_.begin() + first_entry, controls_.end());
    for (const std::shared_ptr<gf::Control>& control : palette_entry_controls_) {
        (*control).visible = false;
    }
    label("palette-before-label", tr("original", "Original"), {20, 161, 355, 24});
    label("palette-after-label", tr("indexed-preview", "Indexed preview"), {405, 161, 355, 24});
    palette_before_ = gf::make_control<gf::RasterCanvas>(gf::StableId("palette-before"));
    palette_after_ = gf::make_control<gf::RasterCanvas>(gf::StableId("palette-after"));
    (*palette_before_).accessible_name = tr("original", "Original");
    (*palette_after_).accessible_name = tr("indexed-preview", "Indexed preview");
    put(palette_before_, {20, 189, 355, 164});
    put(palette_after_, {405, 189, 355, 164});
    palette_status_ = gf::make_control<gf::TextBox>(gf::StableId("palette-status"));
    (*palette_status_).read_only = true;
    (*palette_status_).multiline = true;
    (*palette_status_).auto_scroll = true;
    (*palette_status_).accessible_name = tr("palette-conversion", "Palette conversion");
    put(palette_status_, {20, 363, 740, 68});
    label("palette-contract", tr("other-painting-tools-return-this-image", "Other painting tools return this image to RGBA output."),
          {20, 432, 740, 20});
    error_ = gf::make_control<gf::Label>(gf::StableId("dialog-error"));
    put(error_, {20, 453, 740, 20});
    const std::shared_ptr<gf::Button> import_button =
        button("palette-import", tr("import-palette", "Import palette…"), {20, 474, 160, 28});
    palette_export_ = button("palette-export", tr("export-palette", "Export palette…"), {190, 474, 160, 28});
    for (const std::shared_ptr<gf::Button>& control :
         {import_button, palette_export_, palette_primary_, palette_alt_}) {
        subscriptions_.push_back((*control).clicked().subscribe(
            *this,
            gf::Delegate<gf::ButtonBase&>::bind<EditorDialog, &EditorDialog::palette_file_clicked>(*this)));
    }
    palette_apply_ = button("palette-apply", tr("apply", "Apply"), {550, 474, 100, 28});
    button("dialog-cancel", tr("close", "Close"), {660, 474, 100, 28});
    subscriptions_.push_back(
        (*palette_apply_)
            .clicked()
            .subscribe(
                *this,
                gf::Delegate<gf::ButtonBase&>::bind<EditorDialog, &EditorDialog::palette_clicked>(*this)));
    for (const std::shared_ptr<gf::ComboBox>& control : {palette_depth_, palette_dither_, palette_mode_}) {
        subscriptions_.push_back((*control).selected_index_changed().subscribe(
            *this,
            gf::Delegate<stxlib::Optional<std::size_t>>::bind<EditorDialog,
                                                           &EditorDialog::palette_choice_changed>(*this)));
    }
    subscriptions_.push_back(
        (*palette_threshold_)
            .value_changed()
            .subscribe(*this, gf::Delegate<double>::bind<EditorDialog, &EditorDialog::palette_number_changed>(
                                  *this)));
    subscriptions_.push_back(
        (*palette_entry_)
            .selected_index_changed()
            .subscribe(*this, gf::Delegate<stxlib::Optional<std::size_t>>::bind<
                                  EditorDialog, &EditorDialog::palette_entry_changed>(*this)));
    subscriptions_.push_back(
        (*palette_rgb_)
            .text_changed()
            .subscribe(
                *this,
                gf::Delegate<const std::string&>::bind<EditorDialog, &EditorDialog::palette_text_changed>(
                    *this)));
    subscriptions_.push_back(
        (*palette_matte_)
            .text_changed()
            .subscribe(
                *this,
                gf::Delegate<const std::string&>::bind<EditorDialog, &EditorDialog::palette_text_changed>(
                    *this)));
}
void EditorDialog::palette_choice_changed(stxlib::Optional<std::size_t>) {
    render_icon_palette();
}
void EditorDialog::palette_entry_changed(stxlib::Optional<std::size_t> selected) {
    if (selected.present() && has_icon_palette(palette_source_)) {
        (*palette_rgb_).text = to_hex((*palette_source_.source).palette[*selected.value()]);
    }
    render_icon_palette();
}
void EditorDialog::palette_number_changed(double) {
    render_icon_palette();
}
void EditorDialog::palette_text_changed(const std::string&) {
    render_icon_palette();
}
void EditorDialog::render_icon_palette() {
    if (!attached_window()) {
        return;
    }
    const bool edit_entries = (*palette_mode_).selected_index.read().value_or(0) == 1;
    for (const std::shared_ptr<gf::Control>& control : palette_conversion_controls_) {
        (*control).visible = !edit_entries;
    }
    for (const std::shared_ptr<gf::Control>& control : palette_entry_controls_) {
        (*control).visible = edit_entries;
    }
    palette_result_ = {};
    (*palette_apply_).enabled = false;
    (*palette_export_).enabled = false;
    (*palette_primary_).enabled = false;
    (*palette_alt_).enabled = false;
    (*error_).text = "";
    (*palette_status_).text = "";
    publish_image(render_asset_preview(palette_source_, 355, 164), *palette_before_);
    publish_image(render_asset_preview(palette_source_, 355, 164), *palette_after_);
    try {
        if (edit_entries) {
            Color color;
            if (!from_hex(std::string((*palette_rgb_).text.read()), color)) {
                throw std::runtime_error(tr("enter-a-six-digit-hex-color", "Enter a six-digit hex color, such as #4F81BD."));
            }
            const unsigned entry = static_cast<unsigned>((*palette_entry_).selected_index.read().value_or(0));
            palette_result_ = edit_icon_palette_entry(palette_source_, entry, color);
            (*palette_export_).enabled = true;
            const bool unchanged = palette_result_.source == palette_source_.source;
            (*palette_primary_).enabled = unchanged;
            (*palette_alt_).enabled = unchanged;
            publish_image(render_asset_preview(palette_result_, 355, 164), *palette_after_);
            const std::vector<unsigned>& indices = (*palette_source_.source).indices;
            std::ostringstream status;
            status << tr("palette-entries", "Palette entries") << ": " << entry << " · RGB " << to_hex(color) << '\n'
                   << tr("current-image", "Current image") << ": " << std::count(indices.begin(), indices.end(), entry)
                   << " px · " << (*palette_source_.source).format.bits_per_pixel << " bpp DIB";
            (*palette_status_).text = status.str();
            (*palette_apply_)
                .enabled = (*palette_result_.source).payload != (*palette_source_.source).payload;
            return;
        }
        IconPaletteOptions options;
        const unsigned depths[] = {1, 4, 8};
        options.bits_per_pixel = depths[(*palette_depth_).selected_index.read().value_or(1)];
        options.alpha_threshold = static_cast<unsigned>((*palette_threshold_).value.read());
        options.dither = (*palette_dither_).selected_index.read().value_or(0) == 0
                             ? IconPaletteDither::None
                             : IconPaletteDither::FloydSteinberg;
        if (!from_hex(std::string((*palette_matte_).text.read()), options.matte)) {
            throw std::runtime_error(tr("enter-a-matte-color-as-rrggbb", "Enter a matte color as #RRGGBB."));
        }
        if ((*palette_mode_).selected_index.read().value_or(0) == 2) {
            if (palette_file_colors_.empty()) {
                throw std::runtime_error("Import a palette file before using Shared palette.");
            }
            options.fixed_palette = palette_file_colors_;
        }
        IconPaletteResult converted = convert_icon_palette(palette_source_, options);
        (*palette_export_).enabled = true;
        std::ostringstream text;
        text << tr("current-image", "Current image") << ": " << converted.frame.image.width << " × "
             << converted.frame.image.height << " · " << options.bits_per_pixel << " bpp DIB · "
             << tr("palette-entries", "Palette entries") << ": " << converted.palette.size() << '/'
             << (1u << options.bits_per_pixel) << '\n'
             << tr("transparent-pixels", "Transparent pixels") << ": " << converted.transparent_pixels << " · "
             << tr("partial-alpha-converted", "Partial alpha converted") << ": " << converted.partial_pixels << '\n'
             << "Alpha < " << options.alpha_threshold << " → 0; Alpha ≥ " << options.alpha_threshold
             << " → 255 · " << tr("matte-rgb", "Matte RGB") << ": " << to_hex(options.matte);
        (*palette_status_).text = text.str();
        palette_result_ = std::move(converted.frame);
        publish_image(render_asset_preview(palette_result_, 355, 164), *palette_after_);
        const bool unchanged = icon_source_matches(palette_source_) &&
                               (*palette_source_.source).payload == (*palette_result_.source).payload;
        (*palette_apply_).enabled = !unchanged;
    } catch (const std::exception& exception) {
        (*error_).text = tr_value(exception.what());
    }
}
void EditorDialog::palette_file_clicked(gf::ButtonBase& control) {
    const std::shared_ptr<EditorDialog> keep_alive =
        std::static_pointer_cast<EditorDialog>(shared_from_this());
    const std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor) {
        return;
    }
    try {
        if (control.stable_id().value() == "palette-primary" ||
            control.stable_id().value() == "palette-alt") {
            if (!control.enabled.read()) {
                return;
            }
            if ((*editor).document.revision != palette_revision_ ||
                (*editor).document.atlas_epoch != palette_epoch_ ||
                (*editor).document.atlas.active != palette_current_) {
                throw std::runtime_error(tr("image-changed-reopen-palette-conversion", "Image changed. Reopen Palette conversion."));
            }
            (*editor).choose_icon_index(static_cast<unsigned>((*palette_entry_).selected_index.read().value_or(0)),
                                        control.stable_id().value() == "palette-alt");
            (*editor).close_editor_dialog();
            (*editor).choose_tool(Tool::Pencil);
        } else if (control.stable_id().value() == "palette-import") {
            const std::string path = (*editor).choose_palette_file();
            if (path.empty()) {
                return;
            }
            std::vector<Color> colors = load_icon_palette(path);
            palette_file_colors_ = std::move(colors);
            (*palette_depth_)
                .selected_index = stxlib::Optional<std::size_t>::of(palette_file_colors_.size() <= 2    ? 0
                                                                    : palette_file_colors_.size() <= 16 ? 1
                                                                                                        : 2);
            (*palette_mode_).selected_index = stxlib::Optional<std::size_t>::of(2);
            render_icon_palette();
        } else if (palette_result_.source && (*palette_export_).enabled.read()) {
            static_cast<void>((*editor).export_palette((*palette_result_.source).palette));
        }
    } catch (const std::exception& error) {
        (*error_).text = tr_value(error.what());
    }
}
void EditorDialog::palette_clicked(gf::ButtonBase&) {
    const std::shared_ptr<EditorDialog> keep_alive =
        std::static_pointer_cast<EditorDialog>(shared_from_this());
    const std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor || !(*palette_apply_).enabled.read() || !palette_result_.source) {
        return;
    }
    try {
        Document& document = (*editor).document;
        if (document.revision != palette_revision_ || document.atlas_epoch != palette_epoch_ ||
            document.atlas.active != palette_current_ ||
            document.image.width != palette_source_.image.width ||
            document.image.height != palette_source_.image.height ||
            !std::equal(document.image.pixels.begin(), document.image.pixels.end(),
                        palette_source_.image.pixels.begin(), palette_source_.image.pixels.end(), equal)) {
            throw std::runtime_error(tr("image-changed-reopen-palette-conversion", "Image changed. Reopen Palette conversion."));
        }
        document.require_rgba_transform();
        Image prepared = palette_result_.image;
        document.checkpoint();
        document.image = std::move(prepared);
        document.atlas.icons[palette_current_] = std::move(palette_result_);
        ++document.atlas_epoch;
        (*editor).close_editor_dialog();
        (*editor).refresh();
    } catch (const std::exception& exception) {
        (*error_).text = tr_value(exception.what());
    }
}
} // namespace paint::forms
