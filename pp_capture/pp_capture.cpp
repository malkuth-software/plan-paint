// cp36 integrator's Plan Paint capture program (not part of Plan Paint): renders
// the ribbon demonstrator's looks offscreen, as forms_tests' themed fixture
// does, and writes PNGs: Backstage, the two-pane application menu, the ribbon
// at three widths, a held (pressed) tab and command, and the gold checked tool.
//     pp-capture <out-dir>
#include "forms/editor.hpp"
#include "forms/ribbon.hpp"
#include "plan_paint_theme.hpp"
#include <gui_forms/capture/offscreen_raster/offscreen_raster.hpp>
#include <gui_forms/controls/ribbon.hpp>
#include <gui_forms/theme/theme_compiler/theme_compiler.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gf = gui_forms;
namespace {
std::filesystem::path out_dir;
int failures = 0;

struct Shot {
    std::shared_ptr<paint::forms::Editor> editor;
    std::unique_ptr<gf::Window> window;
    explicit Shot(double width, double height = 820.0) {
        editor = gf::make_control<paint::forms::Editor>(gf::StableId("capture.editor"));
        (*editor).document.new_image(640, 400);
        (*editor).refresh();
        const std::shared_ptr<gf::ApplicationResources> resources = std::make_shared<gf::ApplicationResources>();
        gf::ThemeCompileOptions options{};
        options.base = gf::ThemeBase::gui_forms;
        const gf::ThemePackage packages[] = {paint::plan_paint_theme()};
        const gf::ThemeCompileResult compiled = (*resources).compile_theme_packages(packages, gf::ThemeLibrary{}, options);
        if (!compiled.theme()) {
            std::cerr << "theme refused\n";
        } else {
            (*resources).set_theme(compiled.theme());
        }
        window = std::make_unique<gf::Window>(editor, gf::Size{width, height}, resources);
        (*window).perform_layout();
    }
    std::shared_ptr<gf::Ribbon> bar() const { return std::dynamic_pointer_cast<gf::Ribbon>((*window).find("ribbon-bar")); }
};

void save(const std::optional<gf::WindowCapture>& picture, const std::string& name) {
    std::vector<std::byte> png;
    if (!picture || !gf::encode_window_capture_png(*picture, png)) {
        std::cout << name << ": FAILED\n";
        ++failures;
        return;
    }
    std::ofstream((out_dir / name).string(), std::ios::binary).write(reinterpret_cast<const char*>(png.data()),
                                                                     static_cast<std::streamsize>(png.size()));
    std::cout << name << ": " << png.size() << " bytes\n";
}
gf::OffscreenCaptureOptions at(double scale) {
    gf::OffscreenCaptureOptions options{};
    options.scale = scale;
    return options;
}
// A command's or tab's press point in window coordinates (forms_tests' ribbon_target, reduced).
std::optional<gf::Point> press_point(Shot& shot, const std::string& id) {
    (*shot.window).perform_layout();
    const std::shared_ptr<gf::Ribbon> bar = shot.bar();
    if (!bar) {
        return std::nullopt;
    }
    const gf::Rect origin = (*bar).absolute_bounds();
    auto centre = [&](gf::Rect r) { return gf::Point{origin.x + r.x + r.width / 2, origin.y + r.y + r.height / 2}; };
    for (const gf::Ribbon::CommandItem& command : (*bar).realized_commands()) {
        if (command.stable_id == id && command.parts.command_face.present) {
            const gf::Ribbon::CommandParts& parts = command.parts;
            return centre(parts.command_icon.present ? parts.command_icon.bounds : parts.command_face.bounds);
        }
    }
    for (const gf::Ribbon::Tab& tab : (*bar).realized_tabs()) {
        if (tab.stable_id == id && tab.parts.tab.present) {
            return centre(tab.parts.tab.bounds);
        }
    }
    return std::nullopt;
}
void list_ids(Shot& shot) {
    const std::shared_ptr<gf::Ribbon> bar = shot.bar();
    if (!bar) { return; }
    std::cout << "tabs:";
    for (const gf::Ribbon::Tab& tab : (*bar).realized_tabs()) { std::cout << ' ' << tab.stable_id << (tab.states.selected ? "*" : ""); }
    std::cout << "\ncommands:";
    for (const gf::Ribbon::CommandItem& c : (*bar).realized_commands()) { if (c.parts.command_face.present) std::cout << ' ' << c.stable_id << (c.states.checked ? "[checked]" : ""); }
    std::cout << '\n';
    for (const gf::Ribbon::CommandItem& c : (*bar).realized_commands()) {
        if (c.parts.command_face.present) {
            const gf::Rect b = c.parts.command_face.bounds;
            std::cout << "BOUNDS " << c.stable_id << ' ' << b.x << ' ' << b.y << ' ' << b.width << ' ' << b.height << '\n';
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: pp-capture <out-dir>\n";
        return 2;
    }
    out_dir = argv[1];
    std::filesystem::create_directories(out_dir);
    gf::OffscreenRasterCreateResult created = gf::OffscreenRaster::create();
    std::unique_ptr<gf::OffscreenRaster> raster = created.take_raster();
    if (!raster) {
        std::cerr << "raster: " << created.detail() << '\n';
        return 1;
    }
    {
        Shot shot(1280.0);
        gf::OffscreenAttachment attached(*raster, *shot.window);
        list_ids(shot);
        (*shot.editor).recent.paths = {"pictures/harbour.png", "pictures/lighthouse.png", "pictures/plans.png"};
        (*shot.editor).execute("file-area-backstage");
        (*shot.window).perform_layout();
        const std::shared_ptr<gf::Ribbon> bar = shot.bar();
        if (bar && (*bar).show_backstage()) {
            (*shot.window).perform_layout();
            save(attached.capture_window(at(1.0)), "plan-paint-backstage-1x.png");
            const std::shared_ptr<gf::BackstageView> view = (*bar).backstage.read();
            if (view && (*view).activate("settings")) {
                (*shot.window).perform_layout();
                save(attached.capture_window(at(1.0)), "plan-paint-backstage-settings-1x.png");
            }
            (*bar).close_backstage();
        } else {
            std::cout << "backstage: did not open\n";
            ++failures;
        }
        (*shot.editor).execute("file-area-menu");
        (*shot.window).perform_layout();
        if (bar && (*bar).show_application_menu(gf::MenuOpenMode::pointer)) {
            (*shot.window).perform_layout();
            save(attached.capture_window(at(1.0)), "plan-paint-application-menu-1x.png");
            save(attached.capture_window(at(2.0)), "plan-paint-application-menu-2x.png");
            (*bar).close_menus();
        } else {
            std::cout << "application menu: did not open\n";
            ++failures;
        }
        (*shot.editor).execute("file-area-backstage");
        (*shot.window).perform_layout();
        // The checked (gold) selected tool, and held (pressed) presses on a tab and a command.
        if (bar) {
            save(attached.capture_control(bar, at(2.0)), "plan-paint-ribbon-checked-2x.png");
        }
        for (const char* id : {"paste", "crop", "view-tab"}) {
            const std::optional<gf::Point> point = press_point(shot, id);
            if (!point) {
                std::cout << id << ": not shown\n";
                ++failures;
                continue;
            }
            gf::PointerEvent move{gf::PointerAction::move, gf::PointerButton::none, *point};
            (*shot.window).dispatch_pointer(move);
            (*shot.window).perform_layout();
            gf::PointerEvent down{gf::PointerAction::down, gf::PointerButton::primary, *point};
            (*shot.window).dispatch_pointer(down);
            (*shot.window).perform_layout();
            save(attached.capture_control(bar, at(2.0)), std::string("plan-paint-ribbon-pressed-") + id + "-2x.png");
            gf::PointerEvent up{gf::PointerAction::up, gf::PointerButton::primary, *point};
            (*shot.window).dispatch_pointer(up);
            (*shot.window).perform_layout();
        }
    }
    for (double width : {1280.0, 900.0, 600.0}) {
        Shot shot(width);
        gf::OffscreenAttachment attached(*raster, *shot.window);
        const std::string w = std::to_string(static_cast<int>(width));
        save(attached.capture_window(at(1.0)), "plan-paint-width-" + w + "-1x.png");
        if (shot.bar()) {
            save(attached.capture_control(shot.bar(), at(2.0)), "plan-paint-ribbon-" + w + "-2x.png");
        }
    }
    std::cout << "failures " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
