#include "forms/stored_settings.hpp"

#include "canvas_backing.hpp"
#include "image.hpp"

#include <stxlib/settings.hpp>
#include <stxlib/text.hpp>

#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace paint::forms {
namespace {

constexpr std::string_view recent_list = "documents";

// Text the program holds as a view for the store; empty for text that is
// not UTF-8 (the store would refuse it anyway).
stxlib::TextView view_of(const std::string& text) {
    const stxlib::OperationResult<stxlib::TextView> checked = stxlib::validate_utf8(text.data(), text.size());
    const stxlib::TextView result = checked.succeeded() ? *checked.value() : stxlib::TextView();
    return result;
}
stxlib::TextView view_of(const std::string&& text) = delete;

std::string text_of(const stxlib::TextView text) {
    std::string result(text.data(), static_cast<std::size_t>(text.count()));
    return result;
}

// The keys EditorSettings holds, with its defaults and the bounds its load
// accepts.
bool declare_keys(stxlib::settings::Schema& schema) {
    const EditorSettings defaults{};
    const std::string transparency = to_hex(defaults.transparency_color);
    bool declared = schema.add_text("editor.language", 32, "system").succeeded();
    declared = declared && schema.add_boolean("editor.canvas-controls", defaults.canvas_controls).succeeded();
    declared = declared && schema.add_real("editor.scroll-distance", 0.1, 100.0, defaults.scroll_distance).succeeded();
    declared = declared && schema.add_integer("editor.interface-hue", 0, 359, defaults.interface_hue).succeeded();
    declared = declared && schema.add_boolean("editor.recovery", defaults.recovery_enabled).succeeded();
    declared = declared && schema.add_integer("editor.recovery-seconds", 15, 600, defaults.recovery_seconds).succeeded();
    declared = declared && schema.add_integer("editor.canvas-backing", 0, canvas_backing_count - 1,
                                              static_cast<int>(defaults.canvas_backing)).succeeded();
    declared = declared && schema.add_boolean("editor.solid-transparency", defaults.solid_transparency).succeeded();
    declared = declared && schema.add_text("editor.transparency-color", 16, view_of(transparency)).succeeded();
    declared = declared && schema.add_boolean("editor.drag-shapes", defaults.drag_shapes).succeeded();
    declared = declared && schema.add_boolean("editor.rotate-view", defaults.rotate_view).succeeded();
    return declared;
}

bool make_plan(gui_forms::SettingsPlan& plan) {
    stxlib::OperationResult<gui_forms::SettingsPlan> created = gui_forms::SettingsPlan::create("app.malkuthsoft.planpaint");
    if (created.failed()) return false;
    gui_forms::SettingsPlan made = std::move(created).take_value();
    if (!made.keep_recent_files(recent_list, stored_recent_files).succeeded()) return false;
    if (!declare_keys(made.preferences())) return false;
    plan = std::move(made);
    return true;
}

// The store's values over the editor's.
void read_stored(gui_forms::Settings& stored, EditorSettings& settings, RecentFiles& recent) {
    const stxlib::settings::Store& store = stored.preferences();
    settings.language = text_of(store.text("editor.language"));
    settings.canvas_controls = store.boolean("editor.canvas-controls");
    settings.scroll_distance = store.real("editor.scroll-distance");
    settings.interface_hue = static_cast<int>(store.integer("editor.interface-hue"));
    settings.recovery_enabled = store.boolean("editor.recovery");
    settings.recovery_seconds = static_cast<int>(store.integer("editor.recovery-seconds"));
    settings.canvas_backing = static_cast<CanvasBacking>(store.integer("editor.canvas-backing"));
    settings.solid_transparency = store.boolean("editor.solid-transparency");
    Color colour{};
    if (from_hex(text_of(store.text("editor.transparency-color")), colour)) {
        colour.a = 255;
        settings.transparency_color = colour;
    }
    settings.drag_shapes = store.boolean("editor.drag-shapes");
    settings.rotate_view = store.boolean("editor.rotate-view");
    std::vector<std::string> paths;
    const std::size_t count = stored.recent_file_count(recent_list);
    for (std::size_t index = 0; index < count; ++index) paths.emplace_back(stored.recent_file(recent_list, index));
    recent.paths = std::move(paths);
}

// The editor's values into the store, unsaved.
void write_settings(gui_forms::Settings& stored, const EditorSettings& settings) {
    stxlib::settings::Store& store = stored.preferences();
    const std::string transparency = to_hex(settings.transparency_color);
    // A value out of its range keeps the stored one (the store refuses it).
    static_cast<void>(store.set_text("editor.language", view_of(settings.language)));
    static_cast<void>(store.set_boolean("editor.canvas-controls", settings.canvas_controls));
    static_cast<void>(store.set_real("editor.scroll-distance", settings.scroll_distance));
    static_cast<void>(store.set_integer("editor.interface-hue", settings.interface_hue));
    static_cast<void>(store.set_boolean("editor.recovery", settings.recovery_enabled));
    static_cast<void>(store.set_integer("editor.recovery-seconds", settings.recovery_seconds));
    static_cast<void>(store.set_integer("editor.canvas-backing", static_cast<int>(settings.canvas_backing)));
    static_cast<void>(store.set_boolean("editor.solid-transparency", settings.solid_transparency));
    static_cast<void>(store.set_text("editor.transparency-color", view_of(transparency)));
    static_cast<void>(store.set_boolean("editor.drag-shapes", settings.drag_shapes));
    static_cast<void>(store.set_boolean("editor.rotate-view", settings.rotate_view));
}

void write_recent(gui_forms::Settings& stored, const RecentFiles& recent) {
    static_cast<void>(stored.clear_recent_files(recent_list));
    // Added oldest first, so the most recent ends first.
    for (std::size_t index = recent.paths.size(); index > 0; --index) {
        // A path the store refuses (empty, too long, not UTF-8) stays out.
        static_cast<void>(stored.add_recent_file(recent_list, recent.paths[index - 1]));
    }
}

gui_forms::Settings adopt(stxlib::OperationResult<gui_forms::Settings> opened, EditorSettings& settings,
                          RecentFiles& recent) {
    if (opened.failed()) return gui_forms::Settings{};
    gui_forms::Settings stored = std::move(opened).take_value();
    if (stored.preferences().load_state() == stxlib::settings::LoadState::fresh) {
        // The first run with the store: what the older files held.
        write_settings(stored, settings);
        write_recent(stored, recent);
        static_cast<void>(stored.save());
        return stored;
    }
    read_stored(stored, settings, recent);
    return stored;
}

} // namespace

gui_forms::Settings open_stored_settings(EditorSettings& settings, RecentFiles& recent) {
    gui_forms::SettingsPlan plan;
    if (!make_plan(plan)) return gui_forms::Settings{};
    gui_forms::Settings result = adopt(gui_forms::Settings::open(std::move(plan)), settings, recent);
    return result;
}

gui_forms::Settings open_stored_settings_in(const stxlib::Path& roaming, const stxlib::Path& local,
                                            EditorSettings& settings, RecentFiles& recent) {
    gui_forms::SettingsPlan plan;
    if (!make_plan(plan)) return gui_forms::Settings{};
    gui_forms::Settings result = adopt(gui_forms::Settings::open_in(std::move(plan), roaming, local), settings, recent);
    return result;
}

bool store_editor_settings(gui_forms::Settings& stored, const EditorSettings& settings) {
    if (!stored.valid()) return true;
    write_settings(stored, settings);
    const bool saved = stored.save().succeeded();
    return saved;
}

void store_recent_files(gui_forms::Settings& stored, const RecentFiles& recent) {
    if (!stored.valid()) return;
    write_recent(stored, recent);
    static_cast<void>(stored.save());
}

} // namespace paint::forms
