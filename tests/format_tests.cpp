#include "codecs.hpp"
#include "document.hpp"
#include "fixtures/icon_reference.hpp"
#include "icon_sheet.hpp"
#include "import_codecs.hpp"
#include "conv.hpp"
#include "safe_file.hpp"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
void require(bool value, const char* message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}
void same(const paint::Image& a, const paint::Image& b) {
    require(a.width == b.width && a.height == b.height, "image dimensions differ");
    for (std::size_t i = 0; i < a.pixels.size(); ++i) {
        require(a.pixels[i].a == b.pixels[i].a && (!a.pixels[i].a || paint::equal(a.pixels[i], b.pixels[i])),
                "pixel roundtrip differs");
    }
}
void svg_icon_targets() {
    const std::string path = std::string(FORMAT_FIXTURES) + "/import.svg";
    const paint::ImageContainer source = paint::load_container(path);
    require(paint::svg_source_matches(source.frames[0]), "SVG container retains its validated source");
    paint::Document document;
    document.replace_container(source, path);
    const std::vector<paint::IconGenerationTarget> targets = {
        {0, -1, 16, 16, 32}, {0, -1, 32, 32, 32}, {0, -1, 96, 64, 32}};
    document.generate_icon_targets(targets, {}, false);
    bool differs_from_bitmap = false;
    for (std::size_t index = 0; index < targets.size(); ++index) {
        const paint::IconGenerationTarget& target = targets[index];
        const paint::Image direct = paint::rasterize_svg(path, target.width, target.height);
        same(document.atlas.icons[index].image, direct);
        paint::Image scaled;
        paint::conv_resize(source.frames[0].image, target.width, target.height, scaled);
        differs_from_bitmap = differs_from_bitmap || !std::equal(scaled.pixels.begin(), scaled.pixels.end(), direct.pixels.begin(), direct.pixels.end(), paint::equal);
        require(!document.atlas.icons[index].svg_source, "generated targets are independent ordinary pixel images");
    }
    require(differs_from_bitmap, "fixture must distinguish direct vector rasterization from bitmap resampling");
    const std::vector<std::uint8_t> encoded = paint::encode_icon_container(document.output_container(false));
    const paint::ImageContainer decoded = paint::decode_icon_container(encoded.data(), encoded.size());
    for (std::size_t index = 0; index < decoded.frames.size(); ++index) {
        same(decoded.frames[index].image, document.atlas.icons[index].image);
        require(!decoded.frames[index].svg_source, "standard ICO output contains no retained vector source");
    }
    document.undo();
    require(document.atlas.kind == paint::AtlasKind::None && paint::svg_source_matches(document.output_container(false).frames[0]),
            "Undo generation restores the original raster and its vector eligibility");
    document.checkpoint();
    document.image.reset(160, 100, {30, 220, 70, 255});
    require(!paint::svg_source_matches(document.output_container(false).frames[0]),
            "pixel edits disable automatic use of original SVG geometry");
    document.generate_icon_targets({{0, -1, 24, 24, 32}}, {}, false);
    require(paint::equal(document.image.get(12, 12), {30, 220, 70, 255}),
            "generation must preserve edited bitmap artwork instead of silently reverting to SVG");
    document.undo();
    document.undo();
    require(paint::svg_source_matches(document.output_container(false).frames[0]),
            "Undoing the pixel edit restores vector eligibility");
    document.make_icon_sizes({16, 32}, false);
    same(document.atlas.icons[0].image, paint::rasterize_svg(path, 16, 16));
    document.new_image(12, 12);
    require(!document.svg_source, "new ordinary documents release prior SVG provenance");
}
void write_svg_text(const std::filesystem::path& path, const std::string& text);
void imports() {
    std::string root = FORMAT_FIXTURES;
    paint::Image avif = paint::load_image(root + "/quadrants.avif");
    require(avif.width == 64 && avif.height == 48, "AVIF dimensions differ");
    require(avif.get(12, 12).r > 200 && avif.get(12, 36).b > 220, "AVIF colors or orientation differ");
#ifdef __APPLE__
    paint::Image heif = paint::load_image(root + "/quadrants.heic");
    require(heif.width == 64 && heif.height == 48, "HEIF dimensions differ");
    require(heif.get(12, 12).r > 200 && heif.get(12, 36).b > 220, "HEIF colors or orientation differ");
#endif
    paint::Image svg = paint::load_image(root + "/import.svg");
    require(svg.width == 160 && svg.height == 100, "SVG intrinsic size differs");
    require(svg.get(0, 0).a == 0 && svg.get(15, 32).r > svg.get(15, 32).b &&
                svg.get(50, 32).b > svg.get(50, 32).r,
            "SVG clip or gradient differs");
    require(svg.get(80, 20).g > 250 && svg.get(80, 20).a >= 126 && svg.get(80, 20).a <= 129,
            "SVG transform or unpremultiplication differs");
    bool filters_rejected = false;
    try {
        paint::load_image(root + "/filters.svg");
    } catch (const std::exception& exception) {
        filters_rejected = std::string(exception.what()).find("filters") != std::string::npos;
    }
    require(filters_rejected, "unsupported SVG filters disappeared silently");
    // stx_svg draws no patterns or markers (Q5): the file imports without
    // them, and the source records each kind it dropped, so nothing
    // disappears silently. import.svg's text is drawn (its baseline is at
    // y 90) and nothing of it is dropped. Masks are drawn: the red square's
    // mask shows its left half only.
    const paint::ImageContainer with_text = paint::load_container(root + "/import.svg");
    require(with_text.frames.size() == 1U && with_text.frames[0].svg_source &&
                (*with_text.frames[0].svg_source).dropped.empty(),
            "an SVG whose content is all drawn records something dropped");
    std::size_t text_pixels = 0;
    for (int y = 72; y < 96; ++y) {
        for (int x = 8; x < 70; ++x) {
            text_pixels += with_text.frames[0].image.get(x, y).a > 200 ? 1U : 0U;
        }
    }
    require(text_pixels > 40U, "an SVG's text is not drawn");
    const std::filesystem::path dropped_directory =
        std::filesystem::temp_directory_path() / "plan-paint-svg-dropped-tests";
    std::filesystem::create_directories(dropped_directory);
    const std::filesystem::path dropped_path = dropped_directory / "dropped.svg";
    write_svg_text(dropped_path,
                   "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"32\">"
                   "<defs><pattern id=\"p\" width=\"4\" height=\"4\" patternUnits=\"userSpaceOnUse\">"
                   "<rect width=\"2\" height=\"2\" fill=\"#000\"/></pattern>"
                   "<marker id=\"m\" markerWidth=\"4\" markerHeight=\"4\"><circle cx=\"2\" cy=\"2\" r=\"2\"/></marker>"
                   "<mask id=\"k\"><rect width=\"4\" height=\"8\" fill=\"#fff\"/></mask></defs>"
                   "<rect width=\"64\" height=\"32\" fill=\"#208040\"/>"
                   "<rect x=\"40\" width=\"8\" height=\"8\" fill=\"url(#p)\"/>"
                   "<path d=\"M2 30 L20 30\" stroke=\"#000\" marker-end=\"url(#m)\"/>"
                   "<rect width=\"8\" height=\"8\" fill=\"#f00\" mask=\"url(#k)\"/>"
                   "<text x=\"4\" y=\"22\">Atlas</text></svg>");
    const paint::ImageContainer dropped = paint::load_container(dropped_path.string());
    require(dropped.frames.size() == 1U && dropped.frames[0].svg_source, "an SVG with dropped content is refused");
    const std::string& record = (*dropped.frames[0].svg_source).dropped;
    const char* dropped_kinds[] = {"pattern", "marker"};
    for (const char* kind : dropped_kinds) {
        require(record.find(kind) != std::string::npos, "an SVG's dropped content is not recorded");
    }
    const paint::Image& drawn = dropped.frames[0].image;
    require(drawn.width == 64 && drawn.height == 32 && drawn.get(60, 28).g > 100,
            "an SVG with dropped content does not draw the rest");
    require(record.find("mask") == std::string::npos, "a drawn mask is recorded as dropped");
    require(drawn.get(2, 4).r > 200 && drawn.get(2, 4).g < 60, "a mask hides what its content shows");
    require(drawn.get(6, 4).r < 100 && drawn.get(6, 4).g > 100, "a mask shows what its content hides");
    const char* animations[] = {"/animated.gif", "/animated.png"};
    for (int i = 0; i < 2; ++i) {
        bool rejected = false;
        try {
            paint::load_image(root + animations[i]);
        } catch (const std::exception&) {
            rejected = true;
        }
        require(rejected, "animation container was silently flattened");
    }
    require(!paint::writable_image_path("drawing.svg") && !paint::writable_image_path("drawing.gif") &&
                !paint::writable_image_path("drawing.webp") && !paint::writable_image_path("drawing.avif") &&
                !paint::writable_image_path("drawing.heic"),
            "import-only format marked writable");
}
void icons() {
    paint::ImageContainer indexed =
        paint::decode_icon_container(paint::test::indexed_icon, sizeof(paint::test::indexed_icon));
    const paint::IconFormat indexed_format = paint::icon_output_format(indexed.frames[0], indexed.kind);
    require(indexed_format.storage == paint::IconStorage::Png && indexed_format.bits_per_pixel == 2 &&
                indexed_format.palette_colors == 3 && indexed.frames[0].image.get(1, 0).a == 128,
            "indexed PNG source palette, depth or partial alpha is wrong");
    require(paint::encode_icon_container(indexed) ==
                std::vector<std::uint8_t>(paint::test::indexed_icon,
                                          paint::test::indexed_icon + sizeof(paint::test::indexed_icon)),
            "indexed PNG payload was converted or directory depth changed");
    indexed.frames[0].image.set(0, 0, {30, 40, 50, 255});
    require(paint::icon_output_format(indexed.frames[0], indexed.kind).bits_per_pixel == 32 &&
                paint::icon_output_format(indexed.frames[0], indexed.kind).storage == paint::IconStorage::Dib,
            "edited indexed PNG did not report its planned RGBA save format");
    paint::ImageContainer container;
    container.kind = paint::ContainerKind::Icon;
    const int sizes[] = {16, 32, 48, 256};
    for (int i = 0; i < 4; ++i) {
        paint::IconFrame frame;
        frame.image.reset(sizes[i], sizes[i], {21, 105, 230, 128});
        frame.image.set(0, 0, {0, 0, 0, 0});
        frame.hotspot_x = i + 1;
        frame.hotspot_y = i + 2;
        container.frames.push_back(frame);
    }
    for (int kind = 0; kind < 2; ++kind) {
        container.kind = kind ? paint::ContainerKind::Cursor : paint::ContainerKind::Icon;
        std::vector<std::uint8_t> bytes = paint::encode_icon_container(container);
        paint::ImageContainer loaded = paint::decode_icon_container(bytes.data(), bytes.size());
        require(loaded.frames.size() == 4 && loaded.kind == container.kind,
                "multi-size container lost entries");
        for (int i = 0; i < 4; ++i) {
            same(container.frames[i].image, loaded.frames[i].image);
            const paint::IconFormat format = paint::icon_output_format(loaded.frames[i], loaded.kind);
            require(paint::icon_source_matches(loaded.frames[i]) && format.bits_per_pixel == 32 &&
                        format.storage ==
                            (!kind && i == 3 ? paint::IconStorage::Png : paint::IconStorage::Dib),
                    "imported representation encoding is not identified");
            if (kind) {
                require(loaded.frames[i].hotspot_x == i + 1 && loaded.frames[i].hotspot_y == i + 2,
                        "CUR hotspot lost");
            }
        }
        require(paint::encode_icon_container(loaded) == bytes,
                "untouched generated payloads changed on save");
        for (std::size_t truncated = 0; truncated < bytes.size();
             truncated += std::max(std::size_t(1), bytes.size() / 71)) {
            bool rejected = false;
            try {
                paint::decode_icon_container(bytes.data(), truncated);
            } catch (const std::exception&) {
                rejected = true;
            }
            require(rejected, "truncated icon accepted");
        }
    }
    const std::uint8_t (&legacy)[sizeof(paint::test::legacy_cursor)] = paint::test::legacy_cursor;
    paint::ImageContainer cur = paint::decode_icon_container(legacy, sizeof(legacy));
    require(cur.frames[0].source && (*cur.frames[0].source).format.bits_per_pixel == 1 &&
                (*cur.frames[0].source).format.palette_colors == 2 &&
                paint::icon_source_matches(cur.frames[0]),
            "indexed source depth or palette count missing");
    require(cur.frames[0].image.get(0, 0).a == 255 && cur.frames[0].image.get(1, 0).r == 255,
            "legacy CUR colors wrong");
    require(cur.frames[0].image.get(0, 1).a == 0 && paint::legacy_xor_pixel(cur.frames[0], 3),
            "legacy CUR AND/XOR lost");
    std::vector<std::uint8_t> rewritten = paint::encode_icon_container(cur);
    require(rewritten == std::vector<std::uint8_t>(legacy, legacy + sizeof(legacy)),
            "untouched indexed cursor was converted instead of preserving its original payload");
    paint::ImageContainer hotspot = cur;
    hotspot.frames[0].hotspot_x = 0;
    hotspot.frames[0].hotspot_y = 1;
    const std::vector<std::uint8_t> moved = paint::encode_icon_container(hotspot);
    require(moved[10] == 0 && moved[12] == 1 &&
                std::equal(moved.begin() + 22, moved.end(), rewritten.begin() + 22, rewritten.end()),
            "hotspot-only edit changed indexed pixels or lost new directory coordinates");
    paint::ImageContainer variants = cur;
    variants.frames.push_back(cur.frames[0]);
    variants.frames[0].image.set(0, 0, {20, 40, 60, 255});
    const std::vector<std::uint8_t> variant_bytes = paint::encode_icon_container(variants);
    const paint::ImageContainer variant_copy =
        paint::decode_icon_container(variant_bytes.data(), variant_bytes.size());
    require(variant_copy.frames.size() == 2 && (*variant_copy.frames[0].source).format.bits_per_pixel == 32 &&
                (*variant_copy.frames[1].source).format.bits_per_pixel == 1 &&
                (*variant_copy.frames[1].source).payload == (*cur.frames[0].source).payload,
            "editing one representation converted an untouched same-size indexed variant");
    paint::IconFrame hidden = cur.frames[0];
    hidden.image.set(0, 1, {42, 17, 9, 0});
    require(!paint::icon_source_matches(hidden), "hidden RGB edit incorrectly reused imported bytes");
    hidden = cur.frames[0];
    hidden.xor_pixels[3].r = 10;
    require(!paint::icon_source_matches(hidden), "XOR edit incorrectly reused imported bytes");
    paint::ImageContainer restored = paint::decode_icon_container(rewritten.data(), rewritten.size());
    require(paint::legacy_xor_pixel(restored.frames[0], 3) && restored.frames[0].hotspot_x == 1,
            "legacy CUR save lost XOR or hotspot");
    paint::Document legacy_document;
    legacy_document.replace_container(cur, "legacy.cur");
    legacy_document.checkpoint();
    legacy_document.image.set(0, 0, {40, 60, 80, 255});
    require(!paint::icon_source_matches(legacy_document.output_container(true).frames[0]),
            "pending document edits bypass source comparison");
    legacy_document.undo();
    require(paint::encode_icon_container(legacy_document.output_container(true)) == rewritten,
            "Undo did not restore original indexed payload eligibility");
    legacy_document.flip(true);
    paint::ImageContainer mirrored = legacy_document.output_container(true);
    require(paint::legacy_xor_pixel(mirrored.frames[0], 2) && mirrored.frames[0].hotspot_x == 0,
            "legacy flip lost XOR or hotspot");
    legacy_document.rotate(1);
    paint::ImageContainer turned = legacy_document.output_container(true);
    require(paint::legacy_xor_pixel(turned.frames[0], 0) && turned.frames[0].hotspot_x == 1 &&
                turned.frames[0].hotspot_y == 0,
            "legacy rotation lost XOR or hotspot");
    paint::Document document;
    document.replace_container(container, "test.cur");
    require(document.atlas.count() == 4 && document.image.width == 256, "container did not open all sizes");
    document.atlas_select(0, false);
    document.set_hotspot(12, 14);
    document.checkpoint();
    document.image.set(2, 3, {88, 99, 111, 255});
    document.atlas_select(1, false);
    paint::ImageContainer edited = document.output_container(true);
    require(edited.frames[0].hotspot_x == 12 && edited.frames[0].image.get(2, 3).r == 88,
            "frame edits lost after navigation");
    document.undo();
    require(document.atlas.active == 0 && document.image.get(2, 3).r == 21,
            "undo did not restore the edited icon");
}
void icon_sheets() {
    paint::ImageContainer source;
    source.kind = paint::ContainerKind::Icon;
    paint::IconFrame first, second;
    first.image.reset(5, 3, {90, 120, 150, 128});
    second.image.reset(3, 5, {200, 40, 60, 255});
    source.frames = {first, second};
    paint::IconSheetOptions options;
    options.columns = 2;
    options.padding = 2;
    options.gap = 3;
    options.labels = false;
    options.background = paint::IconSheetBackground::Transparent;
    const paint::IconSheetLayout layout = paint::plan_icon_sheet(source, {0, 1}, options);
    require(layout.width == 17 && layout.height == 9 && layout.cells[0].image.x == 2 &&
                layout.cells[0].image.y == 3 && layout.cells[1].image.x == 11 && layout.cells[1].image.y == 2,
            "odd-size contact sheet centering changed dimensions or resampled artwork");
    const paint::Image transparent = paint::render_icon_sheet(source, {0, 1}, options);
    require(paint::equal(transparent.get(2, 3), first.image.get(0, 0)) && transparent.get(0, 0).a == 0 &&
                paint::equal(transparent.get(11, 2), second.image.get(0, 0)),
            "transparent sheet failed to preserve source alpha and exact pixels");
    options.background = paint::IconSheetBackground::Light;
    const paint::Image light = paint::render_icon_sheet(source, {0, 1}, options);
    paint::Image expected;
    expected.reset(1, 1);
    expected.blend(0, 0, first.image.get(0, 0));
    require(paint::equal(light.get(2, 3), expected.get(0, 0)) && light.get(0, 0).a == 255,
            "opaque proof did not composite straight-alpha pixels over its background");
    options.labels = true;
    const paint::IconSheetLayout reordered = paint::plan_icon_sheet(source, {1, 0, 1}, options);
    require(reordered.cells[0].text.starts_with("#2") && reordered.cells[1].text.starts_with("#1") &&
                reordered.cells[2].source_index == 1,
            "sheet labels or ordering lost original representation identity");
    bool rejected = false;
    try {
        paint::plan_icon_sheet(source, {}, options);
    } catch (const std::exception&) {
        rejected = true;
    }
    require(rejected, "empty contact sheet accepted");
    paint::ImageContainer cursor =
        paint::decode_icon_container(paint::test::legacy_cursor, sizeof(paint::test::legacy_cursor));
    options.labels = false;
    options.padding = 0;
    const paint::Image xor_proof = paint::render_icon_sheet(cursor, {0}, options);
    require(xor_proof.get(1, 1).r == 0 && xor_proof.get(1, 1).a == 255,
            "XOR proof was not evaluated against the selected opaque background");
    options.background = paint::IconSheetBackground::Transparent;
    rejected = false;
    try {
        paint::render_icon_sheet(cursor, {0}, options);
    } catch (const std::exception&) {
        rejected = true;
    }
    require(rejected, "transparent export silently flattened background-dependent XOR");
    std::atomic<bool> cancel{true};
    require(paint::render_icon_sheet(source, {0}, options, &cancel).pixels.empty(),
            "cancelled sheet published partial output");
    source.frames[0].image.reset(256, 256);
    options.columns = 16;
    options.padding = 64;
    options.gap = 64;
    rejected = false;
    try {
        paint::plan_icon_sheet(source, std::vector<int>(256, 0), options);
    } catch (const std::exception&) {
        rejected = true;
    }
    require(rejected, "oversized contact sheet was not rejected at layout preflight");
    require(paint::equal(first.image.get(0, 0), {90, 120, 150, 128}), "proofing mutated source pixels");
}
void atlas() {
    paint::Document document;
    document.new_image(20, 16);
    document.image.set(19, 15, {77, 88, 99, 255});
    paint::AtlasGrid grid;
    grid.rows = 3;
    grid.columns = 3;
    grid.margin_x = 1;
    grid.margin_y = 1;
    grid.spacing_x = 1;
    grid.spacing_y = 1;
    document.configure_atlas(grid);
    require(!document.dirty(), "grid setup dirties pixels");
    require(document.image.width == 5 && document.image.height == 4, "row/column grid size wrong");
    document.checkpoint();
    document.image.set(0, 0, {200, 40, 80, 255});
    document.atlas_select(3, true);
    document.atlas_select(6, true);
    require(document.atlas.sequence == std::vector<int>({0, 3, 6}), "vertical Ctrl sequence wrong");
    document.atlas_step(1);
    require(document.atlas.active == 0 && document.image.get(0, 0).r == 200,
            "selected frame stepping lost edit");
    document.atlas_step(-1);
    require(document.atlas.active == 6, "reverse sequence did not wrap");
    paint::Image sheet = document.output_image();
    require(sheet.width == 20 && sheet.height == 16 && sheet.get(1, 1).r == 200 && sheet.get(19, 15).r == 77,
            "sheet output lost frame or unused edge");
    document.undo();
    require(document.atlas.active == 0 && document.image.get(0, 0).r == 255, "frame undo failed");
    document.redo();
    require(document.output_image().get(1, 1).r == 200, "frame redo failed");
    document.atlas_select(-1, false);
    document.checkpoint();
    document.image.set(7, 6, {11, 22, 33, 255});
    document.atlas_select(4, false);
    require(document.image.get(0, 0).r == 11, "whole-sheet edits not reflected in frame");
    document.leave_atlas();
    require(document.image.width == 20 && document.image.get(7, 6).r == 11, "leaving grid lost edits");
    require(paint::sprite_sheet_filename("hero_walk.png") &&
                paint::sprite_sheet_filename("SPRITE-SHEET.PNG") &&
                !paint::sprite_sheet_filename("family.png"),
            "filename-only heuristic wrong");
}
void write_svg_text(const std::filesystem::path& path, const std::string& text) {
    const std::vector<std::uint8_t> bytes(text.begin(), text.end());
    paint::write_file_atomic(bytes, path.string(), "Could not write the SVG test fixture.");
}
// The message load_image throws for `text`, or empty when it loads.
std::string svg_failure(const std::filesystem::path& path, const std::string& text) {
    write_svg_text(path, text);
    std::string message;
    try {
        static_cast<void>(paint::load_image(path.string()));
    } catch (const std::exception& exception) {
        message = exception.what();
    }
    return message;
}
bool mentions(const std::string& message, const char* part) {
    const bool result = message.find(part) != std::string::npos;
    return result;
}
// SVG is read by stxlib::xml's lenient mode (STXC audit J8, in place of
// TinyXML-2), inspected, and written back in its compact mixed form for
// GUI.Forms' VectorDrawing (stx_svg).
void svg_lenient_xml() {
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "plan-paint-svg-lenient-xml-tests";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path path = directory / "case.svg";
    write_svg_text(path,
                   "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                   "<?xml-stylesheet type=\"text/css\" href=\"theme.css\"?>\n"
                   "<!DOCTYPE svg PUBLIC \"-//W3C//DTD SVG 1.1//EN\"\n"
                   "  \"http://www.w3.org/Graphics/SVG/1.1/DTD/svg11.dtd\" [\n"
                   "  <!ENTITY brand \"PlanPaint\">\n"
                   "  <!-- comment with [ ] and > -->\n"
                   "]>\n"
                   "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"32\" viewBox=\"0 0 64 32\">\n"
                   "  <style><![CDATA[ .box { fill: #208040; } ]]></style>\n"
                   "  <rect class=\"box\" width=\"64\" height=\"32\"/>\n"
                   "  <desc>Hi <tspan>SVG</tspan> &amp; &#x263A;!</desc>\n"
                   "</svg>\n");
    const paint::Image rendered = paint::load_image(path.string());
    require(rendered.width == 64 && rendered.height == 32, "lenient SVG dimensions differ");
    require(rendered.get(60, 2).g > 100 && rendered.get(60, 2).r < 60, "lenient SVG's CDATA style did not apply");
    require(svg_failure(path, "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?>"
                              "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"8\" height=\"8\"/>").empty(),
            "an ASCII SVG labelled ISO-8859-1 did not load");
    require(mentions(svg_failure(path, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"32\">"
                                       "<style><![CDATA[ .x { filter: url(#blur); } ]]></style>"
                                       "<rect class=\"x\" width=\"32\" height=\"32\"/></svg>"),
                     "filters"),
            "a CSS filter in CDATA was not refused");
    require(mentions(svg_failure(path, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"32\">"
                                       "<style>.x { fil<!-- split -->ter: url(#blur); }</style></svg>"),
                     "filters"),
            "a CSS filter split by a comment was not refused");
    require(mentions(svg_failure(path, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"32\">"
                                       "<rect width=\"4\" height=\"4\" FILTER=\"none\" style=\"Filter : url(#b)\"/></svg>"),
                     "filters"),
            "a style attribute filter was not refused");
    require(mentions(svg_failure(path, "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:svg=\"http://www.w3.org/2000/svg\" "
                                       "width=\"32\" height=\"32\"><svg:image width=\"32\" height=\"32\"/></svg>"),
                     "raster image"),
            "a namespaced svg:image element was not refused");
    // Illustrator's export: version 1.1 and namespace URIs as internal
    // entities, expanded as plain text.
    write_svg_text(path,
                   "<?xml version=\"1.1\" encoding=\"utf-8\"?>\n"
                   "<!-- Generator: Adobe Illustrator 27.0.0, SVG Export Plug-In . SVG Version: 6.00 Build 0)  -->\n"
                   "<!DOCTYPE svg PUBLIC \"-//W3C//DTD SVG 1.1//EN\" \"http://www.w3.org/Graphics/SVG/1.1/DTD/svg11.dtd\" [\n"
                   "\t<!ENTITY ns_svg \"http://www.w3.org/2000/svg\">\n"
                   "\t<!ENTITY ns_xlink \"http://www.w3.org/1999/xlink\">\n"
                   "\t<!ENTITY fill_green \"#208040\">\n"
                   "]>\n"
                   "<svg version=\"1.1\" xmlns=\"&ns_svg;\" xmlns:xlink=\"&ns_xlink;\" x=\"0px\" y=\"0px\"\n"
                   "\t width=\"16px\" height=\"8px\" viewBox=\"0 0 16 8\" xml:space=\"preserve\">\n"
                   "<rect width=\"16\" height=\"8\" fill=\"&fill_green;\"/>\n"
                   "</svg>\n");
    const paint::Image illustrator = paint::load_image(path.string());
    require(illustrator.width == 16 && illustrator.height == 8, "Illustrator-style SVG dimensions differ");
    require(illustrator.get(8, 4).g > 100 && illustrator.get(8, 4).r < 60,
            "Illustrator-style SVG's entity-valued fill did not apply");
    require(mentions(svg_failure(path, "<!DOCTYPE svg [<!ENTITY e \"x\">]>"
                                       "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"8\" height=\"8\">&f;</svg>"),
                     "unknown_entity"),
            "an undeclared entity was not refused");
    require(mentions(svg_failure(path, "<!DOCTYPE svg [<!ENTITY a \"lol\"><!ENTITY b \"&a;&a;&a;&a;&a;&a;&a;&a;\">]>"
                                       "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"8\" height=\"8\">&b;</svg>"),
                     "entity_refused"),
            "a nested-entity bomb was not refused");
    require(mentions(svg_failure(path, "<!DOCTYPE svg [<!ENTITY e SYSTEM \"file:///etc/passwd\">]>"
                                       "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"8\" height=\"8\">&e;</svg>"),
                     "entity_refused"),
            "an external entity was not refused");
    {
        // 20,000 bytes referenced 51 times is 1,020,000 expanded bytes, over
        // the 1 MB budget, from a source of about 20 KB.
        std::string expansion = "<!DOCTYPE svg [<!ENTITY big \"" + std::string(20000, 'x') + "\">]>"
                                "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"8\" height=\"8\">";
        for (int reference = 0; reference < 51; ++reference) {
            expansion += "<desc>&big;</desc>";
        }
        expansion += "</svg>";
        require(mentions(svg_failure(path, expansion), "expansion_limit_exceeded"),
                "an expansion over the budget was not refused");
    }
    std::string deep = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\">";
    for (int level = 0; level < 128; ++level) {
        deep += "<g>";
    }
    for (int level = 0; level < 128; ++level) {
        deep += "</g>";
    }
    deep += "</svg>";
    require(mentions(svg_failure(path, deep), "nesting limit"), "129 levels of nesting were not refused");
    std::string many = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\">";
    for (int element = 0; element < 100000; ++element) {
        many += "<g/>";
    }
    many += "</svg>";
    require(mentions(svg_failure(path, many), "element or nesting limit"), "100,001 elements were not refused");
    std::string wide = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\"><g";
    for (int attribute = 0; attribute < 257; ++attribute) {
        wide += " a" + std::to_string(attribute) + "=\"1\"";
    }
    wide += "/></svg>";
    require(mentions(svg_failure(path, wide), "attribute limit"), "257 attributes on one element were not refused");
    std::string total = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\">";
    for (int element = 0; element < 800; ++element) {
        total += "<g";
        for (int attribute = 0; attribute < 251; ++attribute) {
            total += " a" + std::to_string(attribute) + "=\"1\"";
        }
        total += "/>";
    }
    total += "</svg>";
    require(mentions(svg_failure(path, total), "attribute limit"), "200,000 attributes in all were not refused");
    std::filesystem::remove_all(directory);
}
} // namespace
int main() {
    try {
        imports();
        svg_icon_targets();
        svg_lenient_xml();
        icons();
        icon_sheets();
        atlas();
        std::cout << "Import formats, icon/cursor containers, Atlas edits and history passed.\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
