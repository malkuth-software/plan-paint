// Plan Paint's settings in GUI.Forms' settings store (forms/stored_settings):
// the first run imports the older files' values, later runs read the store
// over them, and the editor's changes and recent files are saved there.

#include "forms/stored_settings.hpp"

#include <stxlib/path.hpp>
#include <stxlib/text.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>

namespace {

void require(bool condition, const char* message) {
    if (condition) return;
    std::cerr << message << '\n';
    std::exit(1);
}

stxlib::Path path_of(const std::filesystem::path& path) {
    const std::string text = path.string();
    const stxlib::OperationResult<stxlib::TextView> checked = stxlib::validate_utf8(text.data(), text.size());
    require(checked.succeeded(), "a temporary path is UTF-8");
    stxlib::OperationResult<stxlib::Path> parsed = stxlib::Path::parse(*checked.value());
    require(parsed.succeeded(), "a temporary path parses");
    stxlib::Path result = std::move(parsed).take_value();
    return result;
}

} // namespace

int main() {
    const long long stamp = static_cast<long long>(std::chrono::steady_clock::now().time_since_epoch().count());
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / ("plan_paint_stored_settings_" + std::to_string(stamp));
    const stxlib::Path roaming = path_of(root / "roaming");
    const stxlib::Path local = path_of(root / "local");

    // The first run imports what the older files held.
    paint::EditorSettings legacy{};
    legacy.language = "de-de";
    legacy.scroll_distance = 12.5;
    legacy.interface_hue = 30;
    legacy.rotate_view = true;
    legacy.transparency_color = paint::Color{16, 32, 48, 255};
    paint::RecentFiles legacy_recent{};
    legacy_recent.paths = {"/art/newest.png", "/art/older.png"};
    {
        gui_forms::Settings stored = paint::forms::open_stored_settings_in(roaming, local, legacy, legacy_recent);
        require(stored.valid(), "the store opens");
        require(stored.recent_file_count("documents") == 2U, "the recent files are imported");
    }

    // A later run reads the store over whatever the older files say.
    paint::EditorSettings later{};
    paint::RecentFiles later_recent{};
    {
        gui_forms::Settings stored = paint::forms::open_stored_settings_in(roaming, local, later, later_recent);
        require(stored.valid(), "the store opens again");
        require(later.language == "de-de" && later.scroll_distance == 12.5 && later.interface_hue == 30 &&
                    later.rotate_view && later.transparency_color.r == 16 && later.transparency_color.b == 48,
                "the imported settings read back");
        require(later_recent.paths.size() == 2U && later_recent.paths[0] == "/art/newest.png",
                "the imported recent files read back in order");

        // The editor's changes are saved in the store.
        later.recovery_seconds = 120;
        later.canvas_controls = true;
        require(paint::forms::store_editor_settings(stored, later), "the editor's changes save");
        later_recent.paths.insert(later_recent.paths.begin(), "/art/third.png");
        paint::forms::store_recent_files(stored, later_recent);
        require(stored.finish().succeeded(), "the run finishes");
    }
    paint::EditorSettings third{};
    paint::RecentFiles third_recent{};
    {
        gui_forms::Settings stored = paint::forms::open_stored_settings_in(roaming, local, third, third_recent);
        require(third.recovery_seconds == 120 && third.canvas_controls, "stored changes read back");
        require(third_recent.paths.size() == 3U && third_recent.paths[0] == "/art/third.png",
                "the stored recent list reads back");
    }

    // A store that cannot open leaves the older files' values.
    gui_forms::Settings closed{};
    require(paint::forms::store_editor_settings(closed, third), "a store that did not open has nothing to save");
    require(!closed.valid(), "storing into a store that did not open does nothing");

    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    std::cout << "Plan Paint stored settings: import, read back, store and recent files passed\n";
    return 0;
}
