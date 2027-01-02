#include "forms/editor.hpp"
#include "localization.hpp"
#include "paths.hpp"
#include <chrono>
#include <mutex>
#include <sstream>
#include <stdexcept>
namespace paint::forms {
namespace gf = gui_forms;
struct IconBatchJob {
    IconBatchPlan plan, published;
    IconBatchSettings settings;
    std::vector<std::string> sources;
    std::string directory, error;
    std::mutex mutex;
    std::atomic<bool> cancel{false}, done{false}, delivery_pending{false};
    bool execute = false;
};
namespace {
constexpr int batch_sizes[] = {16, 24, 32, 48, 64, 96, 128, 256};
struct BatchDelivery {
    std::weak_ptr<EditorDialog> owner;
    std::shared_ptr<IconBatchJob> job;
    void operator()() const {
        (*job).delivery_pending.store(false);
        const std::shared_ptr<EditorDialog> dialog = owner.lock();
        if (dialog) {
            (*dialog).deliver_icon_batch(job);
        }
    }
};
struct BatchWork {
    std::shared_ptr<IconBatchJob> job;
    EditorDialog* dispatcher;
    std::weak_ptr<EditorDialog> owner;
    std::chrono::steady_clock::time_point last_progress{};
    static void progress(const IconBatchPlan& plan, void* context) {
        BatchWork& work = *static_cast<BatchWork*>(context);
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        if (now - work.last_progress < std::chrono::milliseconds(100) ||
            (*work.job).delivery_pending.exchange(true)) {
            return;
        }
        work.last_progress = now;
        {
            std::lock_guard<std::mutex> lock((*work.job).mutex);
            (*work.job).published = plan;
        }
        static_cast<void>((*work.dispatcher).begin_invoke(BatchDelivery{work.owner, work.job}));
    }
    void operator()() {
        try {
            if ((*job).execute) {
                run_icon_batch((*job).plan, (*job).cancel, &BatchWork::progress, this);
            } else {
                (*job).plan =
                    plan_icon_batch((*job).sources, (*job).directory, (*job).settings, (*job).cancel);
            }
        } catch (const std::exception& error) {
            std::lock_guard<std::mutex> lock((*job).mutex);
            (*job).error = error.what();
        }
        {
            std::lock_guard<std::mutex> lock((*job).mutex);
            (*job).published = (*job).plan;
        }
        (*job).done.store(true, std::memory_order_release);
        static_cast<void>((*dispatcher).begin_invoke(BatchDelivery{owner, job}));
    }
};
} // namespace
std::vector<std::string> Editor::choose_batch_sources(bool multiple) {
    gf::HostOpenFileDialogRequest request;
    request.title = multiple ? tr("add-files", "Add files…") : tr("stamp-image", "Stamp image…");
    request.allow_multiple = multiple;
    const gf::HostPathDialogResult result = std::get<gf::HostPathDialogResult>(dialog(request).payload);
    return result.outcome == gf::HostDialogOutcome::accepted ? result.paths : std::vector<std::string>{};
}
void EditorDialog::initialize_icon_batch() {
    panel_ = {0, 0, 760, 510};
    batch_sources_ = gf::make_control<gf::ListBox>(gf::StableId("batch-sources"));
    (*batch_sources_).accessible_name = tr("source-files", "Source files");
    put(batch_sources_, {20, 48, 220, 140});
    const std::shared_ptr<gf::Button> add = button("batch-add", tr("add-files", "Add files…"), {20, 198, 110, 28});
    const std::shared_ptr<gf::Button> remove = button("batch-remove", tr("remove", "Remove"), {140, 198, 100, 28});

    batch_operation_ = gf::make_control<gf::ComboBox>(gf::StableId("batch-operation"));
    (*batch_operation_)
        .items = std::vector<std::string>{tr("convert-to-ico", "Convert to ICO"), tr("normalize-sizes", "Normalize sizes"), tr("icon-state-variants", "Icon state variants"),
                    tr("export-representations", "Export representations"), tr("stamp", "Stamp"), tr("shared-palette", "Shared palette")};
    (*batch_operation_).selected_index = stxlib::Optional<std::size_t>::of(0);
    put(batch_operation_, {260, 48, 480, 28});
    const std::size_t normal_begin = controls_.size();
    batch_policy_ = gf::make_control<gf::ComboBox>(gf::StableId("batch-policy"));
    (*batch_policy_)
        .items = std::vector<std::string>{tr("add-missing-sizes-keep-existing-images", "Add missing sizes; keep existing images"),
                    tr("replace-chosen-sizes-keep-other-images", "Replace chosen sizes; keep other images"),
                    tr("exact-profile-remove-unchecked-sizes", "Exact profile; remove unchecked sizes")};
    (*batch_policy_).selected_index = stxlib::Optional<std::size_t>::of(0);
    (*batch_policy_).accessible_name = tr("icon-sizes", "Icon sizes");
    put(batch_policy_, {260, 84, 480, 28});
    for (std::size_t index = 0; index < std::size(batch_sizes); ++index) {
        const std::shared_ptr<gf::CheckBox> size =
            gf::make_control<gf::CheckBox>(gf::StableId("batch-size-" + std::to_string(batch_sizes[index])),
                                           std::to_string(batch_sizes[index]));
        (*size).accessible_name = std::to_string(batch_sizes[index]) + " px";
        (*size).checked = batch_sizes[index] != 96;
        (*size).font = gf::FontSpec{gf::FontRole::control, 12, 400, false};
        put(size, {260 + index * 60.0, 120, 58, 28});
        subscriptions_.push_back((*size).checked_changed().subscribe(
            *this, gf::Delegate<bool>::bind<EditorDialog, &EditorDialog::batch_checked>(*this)));
        batch_sizes_.push_back(size);
        batch_settings_.push_back(size);
    }
    batch_preset_ = gf::make_control<gf::ComboBox>(gf::StableId("batch-preset"));
    (*batch_preset_).items = {tr("normal", "Normal"), tr("hot", "Hot"), tr("disabled", "Disabled")};
    (*batch_preset_).selected_index = stxlib::Optional<std::size_t>::of(2);
    (*batch_preset_).accessible_name = tr("preset", "Preset");
    put(batch_preset_, {260, 156, 220, 28});
    label("batch-saturation-label", tr("saturation", "Saturation %"), {260, 188, 150, 24});
    label("batch-brightness-label", tr("brightness-percent", "Brightness %"), {420, 188, 150, 24});
    label("batch-opacity-label", tr("opacity-percent", "Opacity %"), {580, 188, 150, 24});
    batch_saturation_ = gf::make_control<gf::NumericUpDown>(gf::StableId("batch-saturation"));
    batch_brightness_ = gf::make_control<gf::NumericUpDown>(gf::StableId("batch-brightness"));
    batch_opacity_ = gf::make_control<gf::NumericUpDown>(gf::StableId("batch-opacity"));
    (*batch_saturation_).set_range(0, 200);
    (*batch_brightness_).set_range(-100, 100);
    (*batch_opacity_).set_range(0, 100);
    (*batch_opacity_).value = 55;
    (*batch_saturation_).accessible_name = tr("saturation", "Saturation %");
    (*batch_brightness_).accessible_name = tr("brightness-percent", "Brightness %");
    (*batch_opacity_).accessible_name = tr("opacity-percent", "Opacity %");
    (*batch_operation_).accessible_name = tr("operation", "Operation");
    put(batch_saturation_, {260, 212, 145, 28});
    put(batch_brightness_, {420, 212, 145, 28});
    put(batch_opacity_, {580, 212, 160, 28});
    batch_normal_controls_.assign(controls_.begin() + normal_begin, controls_.end());
    label("batch-destination-label", tr("destination-folder", "Destination folder"), {20, 246, 140, 28});
    batch_destination_ = gf::make_control<gf::TextBox>(gf::StableId("batch-destination"));
    (*batch_destination_).accessible_name = tr("destination-folder", "Destination folder");
    put(batch_destination_, {165, 246, 375, 28});
    const std::shared_ptr<gf::Button> folder =
        button("batch-folder", tr("choose-folder", "Choose folder…"), {550, 246, 190, 28});
    label("batch-collision-label", tr("output", "Output"), {20, 282, 140, 28});
    batch_collision_ = gf::make_control<gf::ComboBox>(gf::StableId("batch-collision"));
    (*batch_collision_).items = {tr("new-output-folder", "New output folder"), tr("skip-existing", "Skip existing"), tr("rename-outputs", "Rename outputs"), tr("replace-existing", "Replace existing")};
    (*batch_collision_).selected_index = stxlib::Optional<std::size_t>::of(0);
    (*batch_collision_).accessible_name = tr("output", "Output");
    put(batch_collision_, {165, 282, 280, 28});
    const std::shared_ptr<gf::Button> review =
        button("batch-review", tr("review-outputs", "Review outputs"), {550, 282, 190, 28});
    batch_manifest_ = gf::make_control<gf::TextBox>(gf::StableId("batch-manifest"));
    (*batch_manifest_).multiline = true;
    (*batch_manifest_).read_only = true;
    (*batch_manifest_).word_wrap = false;
    (*batch_manifest_).auto_scroll = true;
    (*batch_manifest_).accessible_name = tr("output-manifest", "Output manifest");
    put(batch_manifest_, {20, 318, 720, 80});
    batch_status_ = gf::make_control<gf::Label>(gf::StableId("batch-status"));
    put(batch_status_, {20, 402, 720, 24});
    error_ = gf::make_control<gf::Label>(gf::StableId("dialog-error"));
    (*error_).text_wrapping = gf::TextWrapping::word;
    put(error_, {20, 428, 720, 26});
    batch_report_ = button("batch-report", tr("save-report", "Save report…"), {20, 466, 160, 28});
    batch_run_ = button("batch-run", tr("run", "Run"), {350, 466, 120, 28});
    batch_cancel_ = button("batch-cancel", tr("cancel", "Cancel"), {485, 466, 120, 28});
    button("dialog-cancel", tr("close", "Close"), {620, 466, 120, 28});
    (*batch_cancel_).enabled = false;
    batch_settings_.insert(batch_settings_.end(),
                           {batch_sources_, add, remove, batch_operation_, batch_policy_, batch_preset_,
                            batch_saturation_, batch_brightness_, batch_opacity_, batch_destination_, folder,
                            batch_collision_, review});
    for (const std::shared_ptr<gf::Button>& control :
         {add, remove, folder, review, batch_report_, batch_run_, batch_cancel_}) {
        subscriptions_.push_back((*control).clicked().subscribe(
            *this, gf::Delegate<gf::ButtonBase&>::bind<EditorDialog, &EditorDialog::batch_clicked>(*this)));
    }
    for (const std::shared_ptr<gf::ComboBox>& control : {batch_operation_, batch_policy_, batch_collision_}) {
        subscriptions_.push_back((*control).selected_index_changed().subscribe(
            *this,
            gf::Delegate<stxlib::Optional<std::size_t>>::bind<EditorDialog, &EditorDialog::batch_choice_changed>(
                *this)));
    }
    subscriptions_.push_back(
        (*batch_preset_)
            .selected_index_changed()
            .subscribe(*this, gf::Delegate<stxlib::Optional<std::size_t>>::bind<
                                  EditorDialog, &EditorDialog::batch_preset_changed>(*this)));
    for (const std::shared_ptr<gf::NumericUpDown>& control :
         {batch_saturation_, batch_brightness_, batch_opacity_}) {
        subscriptions_.push_back((*control).value_changed().subscribe(
            *this, gf::Delegate<double>::bind<EditorDialog, &EditorDialog::batch_number_changed>(*this)));
    }
    subscriptions_.push_back(
        (*batch_destination_)
            .text_changed()
            .subscribe(
                *this,
                gf::Delegate<const std::string&>::bind<EditorDialog, &EditorDialog::batch_text_changed>(
                    *this)));
    initialize_batch_stamp();
    initialize_batch_palette();
    refresh_batch_sources();
    invalidate_batch();
}
void EditorDialog::refresh_batch_sources() {
    const std::shared_ptr<Editor> editor = editor_.lock();
    if (editor) {
        std::vector<std::string> labels;
        for (std::size_t index = 0; index < (*editor).batch_sources.size(); ++index) {
            const std::string& path = (*editor).batch_sources[index];
            labels.push_back("#" + std::to_string(index + 1) + " " +
                             path_to_utf8(path_from_utf8(path).filename()) + " — " + path);
        }
        (*batch_sources_).items = labels;
        if ((*batch_destination_).text.read().empty() && !(*editor).batch_sources.empty()) {
            (*batch_destination_).text = path_to_utf8(
                std::filesystem::absolute(path_from_utf8((*editor).batch_sources.front())).parent_path());
        }
    }
}
void EditorDialog::stop_icon_batch() {
    if (batch_job_) {
        (*batch_job_).cancel.store(true);
    }
    if (batch_worker_.joinable()) {
        batch_worker_.join();
    }
    batch_job_.reset();
}
void EditorDialog::invalidate_batch() {
    if (synchronizing_) {
        return;
    }
    stop_icon_batch();
    (*batch_run_).enabled = false;
    (*batch_report_).enabled = false;
    (*batch_manifest_).text = "";
    (*error_).text = "";
    (*batch_status_).text = tr("review-outputs", "Review outputs");
    (*batch_stamp_before_).clear_bitmap();
    (*batch_stamp_after_).clear_bitmap();
    update_batch_controls();
}
void EditorDialog::update_batch_controls() {
    const std::size_t operation = (*batch_operation_).selected_index.read().value_or(0);
    const bool stamping = operation == 4;
    for (const std::shared_ptr<gf::Control>& control : batch_normal_controls_) {
        (*control).visible = !stamping && operation != 5;
    }
    for (const std::shared_ptr<gf::Control>& control : batch_stamp_controls_) {
        (*control).visible = stamping;
    }
    for (const std::shared_ptr<gf::Control>& control : batch_palette_controls_) {
        (*control).visible = operation == 5;
    }
    (*batch_sources_).set_requested_bounds({20, 48, 220, stamping ? 56.0 : 140.0});
    (*batch_stamp_matte_).enabled = stamping && (*batch_stamp_flatten_).checked.read();
    (*batch_policy_).enabled = operation == 1;
    for (const std::shared_ptr<gf::CheckBox>& size : batch_sizes_) {
        (*size).enabled = operation < 2;
    }
    (*batch_preset_).enabled = operation == 2;
    (*batch_saturation_).enabled = operation == 2;
    (*batch_brightness_).enabled = operation == 2;
    (*batch_opacity_).enabled = operation == 2;
}
void EditorDialog::batch_choice_changed(stxlib::Optional<std::size_t>) {
    invalidate_batch();
}
void EditorDialog::batch_number_changed(double) {
    invalidate_batch();
}
void EditorDialog::batch_text_changed(const std::string&) {
    invalidate_batch();
}
void EditorDialog::batch_checked(bool) {
    invalidate_batch();
}
void EditorDialog::batch_preset_changed(stxlib::Optional<std::size_t> index) {
    const IconStateRecipe recipe = icon_state_preset(static_cast<IconStatePreset>(index.value_or(2)));
    synchronizing_ = true;
    (*batch_saturation_).value = recipe.saturation;
    (*batch_brightness_).value = recipe.brightness;
    (*batch_opacity_).value = recipe.opacity;
    synchronizing_ = false;
    invalidate_batch();
}
void EditorDialog::start_icon_batch(bool execute) {
    const std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor) {
        return;
    }
    IconBatchPlan approved;
    if (execute) {
        if (!batch_job_ || !(*batch_job_).done.load() || !icon_batch_ready((*batch_job_).plan)) {
            return;
        }
        approved = (*batch_job_).plan;
    }
    stop_icon_batch();
    batch_job_ = std::make_shared<IconBatchJob>();
    IconBatchJob& job = *batch_job_;
    job.plan = std::move(approved);
    job.execute = execute;
    job.sources = (*editor).batch_sources;
    job.directory = (*batch_destination_).text.read();
    job.settings.operation =
        static_cast<IconBatchOperation>((*batch_operation_).selected_index.read().value_or(0));
    job.settings.sizes_policy = static_cast<IconSizePolicy>((*batch_policy_).selected_index.read().value_or(0));
    const std::size_t output_mode = (*batch_collision_).selected_index.read().value_or(0);
    job.settings.new_directory = output_mode == 0;
    job.settings.collision = static_cast<IconExportCollision>(output_mode == 0 ? 0 : output_mode - 1);
    job.settings.sizes.clear();
    for (std::size_t index = 0; index < batch_sizes_.size(); ++index) {
        if ((*batch_sizes_[index]).checked.read()) {
            job.settings.sizes.push_back(batch_sizes[index]);
        }
    }
    job.settings.recipe.preset = static_cast<IconStatePreset>((*batch_preset_).selected_index.read().value_or(2));
    job.settings.recipe.saturation = (*batch_saturation_).value.read();
    job.settings.recipe.brightness = (*batch_brightness_).value.read();
    job.settings.recipe.opacity = (*batch_opacity_).value.read();
    if (job.settings.operation == IconBatchOperation::Palette) {
        read_batch_palette(job.settings);
    }
    if (job.settings.operation == IconBatchOperation::Stamp) {
        read_batch_stamp(job.settings);
    }
    for (const std::shared_ptr<gf::Control>& control : batch_settings_) {
        (*control).enabled = false;
    }
    (*batch_run_).enabled = false;
    (*batch_report_).enabled = false;
    (*batch_cancel_).enabled = true;
    (*error_).text = "";
    (*batch_status_).text = execute ? tr("running", "Running") : tr("preparing-preview", "Preparing preview…");
    batch_worker_ =
        std::thread(BatchWork{batch_job_, this, std::static_pointer_cast<EditorDialog>(shared_from_this())});
}
void EditorDialog::deliver_icon_batch(const std::shared_ptr<IconBatchJob>& job) {
    if (!attached_window() || job != batch_job_) {
        return;
    }
    const bool done = (*job).done.load(std::memory_order_acquire);
    if (done && batch_worker_.joinable()) {
        batch_worker_.join();
    }
    IconBatchPlan published;
    std::string error;
    {
        std::lock_guard<std::mutex> lock((*job).mutex);
        published = (*job).published;
        error = (*job).error;
    }
    std::ostringstream text;
    if (!published.directory.empty()) {
        text << tr_value(published.create_directory ? "New output folder" : "Destination folder") << ": "
             << path_to_utf8(published.directory) << '\n';
    }
    int completed = 0, failed = 0, skipped = 0, cancelled = 0;
    for (const IconBatchEntry& entry : published.entries) {
        text << '#' << entry.source + 1 << ' '
             << path_to_utf8(path_from_utf8(published.sources[entry.source].path).filename()) << " → "
             << entry.filename << " · " << tr_value(icon_export_state_name(entry.state));
        if (entry.replaces_existing) {
            text << " · " << tr("replace-existing", "Replace existing");
        }
        text << "\n  " << entry.summary;
        if (!entry.diagnostic.empty()) {
            text << " · " << entry.diagnostic;
        }
        text << '\n';
        completed += entry.state == IconExportState::Completed;
        failed += entry.state == IconExportState::Failed;
        skipped += entry.state == IconExportState::Skipped;
        cancelled += entry.state == IconExportState::Cancelled;
    }
    (*batch_manifest_).text = text.str();
    (*batch_manifest_).select(gf::Utf8Offset{0}, gf::Utf8Offset{0});
    (*batch_status_)
        .text = std::to_string(completed) + " " + tr("completed", "Completed") + " · " + std::to_string(failed) + " " +
                  tr("failed", "Failed") + " · " + std::to_string(skipped) + " " + tr("skipped", "Skipped") + " · " +
                  std::to_string(cancelled) + " " + tr("cancelled", "Cancelled");
    (*error_).text = tr_value(error);
    if (done) {
        show_batch_stamp(published);
        for (const std::shared_ptr<gf::Control>& control : batch_settings_) {
            (*control).enabled = true;
        }
        update_batch_controls();
    }
    (*batch_cancel_).enabled = !done;
    (*batch_run_).enabled = done && !(*job).execute && error.empty() && icon_batch_ready(published);
    (*batch_report_).enabled = done && !published.entries.empty();
}
void EditorDialog::batch_clicked(gf::ButtonBase& control) {
    const std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor) {
        return;
    }
    try {
        const std::string id(control.stable_id().value());
        if (id == "batch-add") {
            const std::vector<std::string> files = (*editor).choose_batch_sources();
            if ((*editor).batch_sources.size() + files.size() > 256) {
                throw std::runtime_error("Choose at most 256 source files.");
            }
            (*editor).batch_sources.insert((*editor).batch_sources.end(), files.begin(), files.end());
            refresh_batch_sources();
            invalidate_batch();
        } else if (id == "batch-palette-browse") {
            const std::string path = (*editor).choose_palette_file();
            if (!path.empty()) {
                (*batch_palette_path_).text = path;
            }
        } else if (id == "batch-stamp-browse") {
            const std::vector<std::string> files = (*editor).choose_batch_sources(false);
            if (!files.empty()) {
                (*batch_stamp_path_).text = files.front();
            }
        } else if (id == "batch-remove") {
            const stxlib::Optional<std::size_t> selected = (*batch_sources_).selected_index();
            if (selected.present() && *selected.value() < (*editor).batch_sources.size()) {
                (*editor).batch_sources.erase((*editor).batch_sources.begin() + *selected.value());
                refresh_batch_sources();
                invalidate_batch();
            }
        } else if (id == "batch-folder") {
            const std::string folder =
                (*editor).choose_export_directory(std::string((*batch_destination_).text.read()));
            if (!folder.empty()) {
                (*batch_destination_).text = folder;
            }
        } else if (id == "batch-review" || id == "batch-run") {
            start_icon_batch(id == "batch-run");
        } else if (id == "batch-cancel" && batch_job_) {
            (*batch_job_).cancel.store(true);
        } else if (id == "batch-report" && batch_job_ && (*batch_job_).done.load()) {
            static_cast<void>((*editor).save_export_report(icon_batch_report((*batch_job_).plan),
                                                           "icon-batch-report.json"));
        }
    } catch (const std::exception& error) {
        (*error_).text = tr_value(error.what());
    }
}
} // namespace paint::forms
