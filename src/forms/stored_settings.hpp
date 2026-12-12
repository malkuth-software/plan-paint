#pragma once

// Plan Paint's settings in GUI.Forms' settings store (gui_forms::Settings,
// identity app.malkuthsoft.planpaint): the editor settings in the roaming
// preferences file and the recent files in the local recent file. The first
// run with the store imports what the older files held (settings.txt, the
// RSPS form, and recent.bin), which this release still writes beside it, so
// an older Plan Paint keeps working; a later release stops writing them.

#include "desktop.hpp"

#include <gui_forms/controls/settings.hpp>

#include <stxlib/path.hpp>

#include <cstddef>

namespace paint::forms {

// The recent list's length, as RecentFiles keeps it.
inline constexpr std::size_t stored_recent_files = 12;

// Opens the store in the user's configuration folders. On its first run
// (no preferences file yet) it imports `settings` and `recent`, which the
// caller loaded from the older files; afterwards it overwrites them with
// what the store holds. An invalid Settings (valid() false) when the store
// cannot open, leaving both as they were: the program runs on the older
// files alone.
[[nodiscard]] gui_forms::Settings open_stored_settings(EditorSettings& settings, RecentFiles& recent);
// The same in folders of the caller's choosing (tests).
[[nodiscard]] gui_forms::Settings open_stored_settings_in(const stxlib::Path& roaming, const stxlib::Path& local,
                                                          EditorSettings& settings, RecentFiles& recent);

// Writes the editor settings into the store and saves. False when the save
// failed (the change stays in the store for the next save); true for an
// invalid Settings, which has nothing to save.
[[nodiscard]] bool store_editor_settings(gui_forms::Settings& stored, const EditorSettings& settings);
// Writes the recent list, most recent first, and saves.
void store_recent_files(gui_forms::Settings& stored, const RecentFiles& recent);

} // namespace paint::forms
