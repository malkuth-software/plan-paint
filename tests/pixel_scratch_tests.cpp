// The pixel scratch (src/pixel_scratch.hpp) against the pixel-index hash maps
// it replaced (tests/pixel_scratch_reference.hpp, the code of f374820). Each
// test runs one scripted stroke through the old code and the current code on
// equal images and requires the same pixels, colour for colour: the old
// output is recorded by running the old code beside the new.
#include "pixel_scratch_reference.hpp"
#include "material.hpp"
#include "paint_tools.hpp"
#include "pixel_scratch.hpp"
#include "spirograph.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
const paint::Color paper{245, 241, 235, 255};

void require(bool value, const std::string& message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}
void require_same(const paint::Image& expected, const paint::Image& actual, const std::string& what) {
    require(expected.width == actual.width && expected.height == actual.height, what + ": image size differs");
    std::size_t changed = 0;
    for (std::size_t i = 0; i < expected.pixels.size(); ++i) {
        const paint::Color a = expected.pixels[i], b = actual.pixels[i];
        require(a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a,
                what + ": pixel " + std::to_string(i % static_cast<std::size_t>(expected.width)) + "," +
                    std::to_string(i / static_cast<std::size_t>(expected.width)) + " differs");
    }
    for (std::size_t i = 0; i < expected.pixels.size(); ++i) {
        changed += paint::equal(expected.pixels[i], paper) ? 0 : 1;
    }
    require(changed > 0, what + ": the stroke drew nothing");
}


// A scripted pointer path: a loop and a return over itself, so later moves
// revisit pixels the stroke already holds.
std::vector<paint::Point> pointer_path(double cx, double cy, double rx, double ry, int moves) {
    std::vector<paint::Point> points;
    for (int i = 0; i <= moves; ++i) {
        const double t = 2.4 * std::numbers::pi * i / moves;
        points.push_back({cx + rx * std::cos(t) + 0.37 * i, cy + ry * std::sin(1.5 * t)});
    }
    for (int i = moves; i >= 0; i -= 3) {
        points.push_back({points[static_cast<std::size_t>(i)].x + 1.25, points[static_cast<std::size_t>(i)].y - 0.75});
    }
    return points;
}

void material_brush(int radius, bool smooth) {
    paint::Ink ink;
    ink.brush = paint::Brush::Round;
    ink.size = 2 * radius;
    ink.smooth = smooth;
    ink.primary = {40, 90, 160, 220};
    paint::Image expected, actual;
    expected.reset(4 * radius + 220, 3 * radius + 140, paper);
    actual = expected;
    reference::MaterialStroke old_stroke;
    paint::MaterialStroke stroke;
    const std::vector<paint::Point> path =
        pointer_path(expected.width * 0.5, expected.height * 0.5, expected.width * 0.3, expected.height * 0.3, 40);
    for (std::size_t i = 1; i < path.size(); ++i) {
        old_stroke.segment(expected, path[i - 1], path[i], ink);
        stroke.segment(actual, path[i - 1], path[i], ink);
    }
    require_same(expected, actual,
                 "material brush radius " + std::to_string(radius) + (smooth ? " smooth" : " hard"));
    // A second stroke after clear() starts a new coat in both.
    stroke.clear();
    reference::MaterialStroke fresh;
    for (std::size_t i = 1; i < path.size(); i += 2) {
        fresh.segment(expected, path[i - 1], path[i], ink);
        stroke.segment(actual, path[i - 1], path[i], ink);
    }
    require_same(expected, actual, "material brush radius " + std::to_string(radius) + " after clear");
}

void filled_outline() {
    paint::Ink fill_ink;
    fill_ink.primary = {200, 160, 40, 255};
    paint::Ink outline;
    outline.size = 9;
    outline.primary = {30, 40, 120, 230};
    const std::vector<paint::Point> polygon{{20.3, 18.6}, {170.2, 30.1}, {150.7, 120.4}, {60.1, 140.9}, {14.8, 90.2}};
    paint::Image expected, actual;
    expected.reset(200, 160, paper);
    actual = expected;
    reference::FillBoundary old_boundary;
    paint::FillBoundary boundary;
    reference::material_fill(expected, polygon, fill_ink, paint::Brush::Round, &old_boundary);
    paint::material_fill(actual, polygon, fill_ink, paint::Brush::Round, &boundary);
    require_same(expected, actual, "material fill with a boundary");
    std::size_t held = 0;
    for (int y = 0; y < actual.height; ++y) {
        for (int x = 0; x < actual.width; ++x) {
            const bool old_has = old_boundary.contains(y * actual.width + x);
            require(old_has == boundary.contains(x, y), "the fill boundary holds different pixels");
            held += old_has ? 1 : 0;
        }
    }
    require(held > 0, "the fill boundary is empty");
    reference::MaterialStroke old_coat(&old_boundary);
    paint::MaterialStroke coat(&boundary);
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        old_coat.segment(expected, polygon[i], polygon[(i + 1) % polygon.size()], outline);
        coat.segment(actual, polygon[i], polygon[(i + 1) % polygon.size()], outline);
    }
    require_same(expected, actual, "outline over its fill boundary");
}

paint::Image carpet_tile() {
    paint::Image tile;
    tile.reset(23, 17, {0, 0, 0, 255});
    for (int y = 0; y < tile.height; ++y) {
        for (int x = 0; x < tile.width; ++x) {
            tile.set(x, y,
                     {static_cast<std::uint8_t>(40 + 9 * x), static_cast<std::uint8_t>(30 + 11 * y),
                      static_cast<std::uint8_t>((x * y * 7) % 256), 255});
        }
    }
    return tile;
}

void carpet(double diameter, bool wrap) {
    const paint::Image tile = carpet_tile();
    paint::Image expected, actual;
    expected.reset(260, 180, paper);
    actual = expected;
    reference::CarpetStroke old_stroke;
    paint::CarpetStroke stroke;
    // With wrap the path runs off the left and bottom edges.
    const std::vector<paint::Point> path = wrap ? pointer_path(30, 160, 90, 50, 36) : pointer_path(130, 90, 80, 50, 36);
    for (std::size_t i = 1; i < path.size(); ++i) {
        old_stroke.segment(expected, path[i - 1], path[i], diameter, tile, .7, wrap);
        stroke.segment(actual, path[i - 1], path[i], diameter, tile, .7, wrap);
    }
    require_same(expected, actual,
                 "carpet diameter " + std::to_string(static_cast<int>(diameter)) + (wrap ? " wrapped" : ""));
}

// The dry pen brushes (pencil, crayon, pastel, charcoal) keep what each
// pixel held before the stroke, so overlapping dabs never stack.
void pen_brush(paint::Brush brush, int size, bool wrap) {
    paint::Ink ink;
    paint::select_brush(ink, brush);
    ink.brush = brush;
    ink.size = size;
    ink.primary = {50, 45, 60, 255};
    paint::Image expected, actual;
    expected.reset(2 * size + 200, 2 * size + 130, paper);
    actual = expected;
    reference::DynamicBrushStroke old_stroke;
    paint::DynamicBrushStroke stroke;
    const std::vector<paint::Point> path =
        wrap ? pointer_path(20, expected.height - 15.0, expected.width * 0.4, expected.height * 0.4, 36)
             : pointer_path(expected.width * 0.5, expected.height * 0.5, expected.width * 0.3, expected.height * 0.3,
                            36);
    for (std::size_t i = 1; i < path.size(); ++i) {
        old_stroke.segment(expected, path[i - 1], path[i], ink, false, wrap);
        stroke.segment(actual, path[i - 1], path[i], ink, false, wrap);
    }
    require_same(expected, actual,
                 "pen brush " + std::to_string(static_cast<int>(brush)) + " size " + std::to_string(size) +
                     (wrap ? " wrapped" : ""));
}

void spirograph_pegs() {
    paint::Spirograph apparatus;
    const std::array<paint::Color, 4> inks{
        paint::Color{25, 80, 170, 255}, paint::Color{200, 40, 60, 200}, paint::Color{30, 150, 70, 255},
        paint::Color{120, 60, 160, 180}};
    const std::array<int, 4> widths{1, 3, 6, 2};
    for (int peg = 0; peg < 4; ++peg) {
        apparatus.pegs[static_cast<std::size_t>(peg)].ink = inks[static_cast<std::size_t>(peg)];
        apparatus.pegs[static_cast<std::size_t>(peg)].width = widths[static_cast<std::size_t>(peg)];
    }
    paint::Image base;
    base.reset(240, 200, paper);
    paint::Image expected = base, actual = base;
    reference::SpirographStroke old_stroke;
    paint::SpirographStroke stroke;
    // Four pens on crossing epicycles, half a pixel of travel per trace and
    // 24 traces per pen per pointer move, as Spirograph::advance makes them.
    const int moves = 30, steps = 24;
    for (int move = 0; move < moves; ++move) {
        std::vector<paint::SpiroTrace> traces;
        for (int step = 0; step < steps; ++step) {
            for (int peg = 0; peg < 4; ++peg) {
                const double r = 40 + 15 * peg, phase = 0.8 * peg;
                const double a = (move * steps + step) * 0.5 / r + phase, b = (move * steps + step + 1) * 0.5 / r + phase;
                const paint::Point start{120 + r * std::cos(a) + 12 * std::cos(5 * a),
                                         100 + r * std::sin(a) + 12 * std::sin(5 * a)};
                const paint::Point end{120 + r * std::cos(b) + 12 * std::cos(5 * b),
                                       100 + r * std::sin(b) + 12 * std::sin(5 * b)};
                traces.push_back({start, end, inks[static_cast<std::size_t>(peg)],
                                  widths[static_cast<std::size_t>(peg)], peg});
            }
        }
        const paint::Rect old_damage = old_stroke.render(expected, base, apparatus, traces);
        const paint::Rect damage = stroke.render(actual, base, apparatus, traces);
        require(old_damage.x == damage.x && old_damage.y == damage.y && old_damage.w == damage.w &&
                    old_damage.h == damage.h,
                "spirograph damage differs");
    }
    require_same(expected, actual, "spirograph with four pegs");
    old_stroke.clear();
    stroke.clear();
    std::vector<paint::SpiroTrace> again{{{20, 20}, {220, 180}, inks[1], 3, 1}, {{20, 180}, {220, 20}, inks[2], 6, 2}};
    old_stroke.render(expected, base, apparatus, again);
    stroke.render(actual, base, apparatus, again);
    require_same(expected, actual, "spirograph after clear");
}

void scratch_basics() {
    paint::PixelScratch<paint::Color> scratch;
    require(scratch.empty() && !scratch.find(0, 0), "a new scratch holds a pixel");
    bool inserted = false;
    const paint::Color transparent{0, 0, 0, 0};
    paint::Color& first = scratch.try_emplace(100, 70, 99, 69, transparent, inserted);
    require(inserted && paint::equal(first, transparent), "the first value is not the one made");
    // A value equal to the zero colour is still present: presence is a bit.
    require(scratch.contains(99, 69) && !scratch.contains(98, 69) && !scratch.contains(100, 69),
            "presence is read from the value");
    scratch.try_emplace(100, 70, 99, 69, paper, inserted) = paper;
    require(!inserted && paint::equal(*scratch.find(99, 69), paper), "a present value is made again");
    for (int i = 0; i < 70; ++i) {
        scratch.try_emplace(100, 70, i, i, paper, inserted);
    }
    scratch.clear();
    require(scratch.empty() && !scratch.find(99, 69) && !scratch.find(5, 5), "clear keeps a value");
    scratch.try_emplace(100, 70, 5, 5, paper, inserted);
    require(inserted, "a cleared pixel is still present");
    scratch.try_emplace(40, 40, 5, 5, transparent, inserted);
    require(inserted && !scratch.find(60, 60), "another image size keeps the old values");
    bool refused = false;
    try {
        scratch.try_emplace(40, 40, 40, 0, paper, inserted);
    } catch (const std::out_of_range&) {
        refused = true;
    }
    require(refused, "a pixel outside the image is accepted");
    scratch.release();
    require(scratch.empty() && !scratch.find(5, 5), "release keeps a value");
}
} // namespace

int main() {
    try {
        scratch_basics();
        material_brush(10, true);
        material_brush(50, true);
        material_brush(10, false);
        filled_outline();
        carpet(20, false);
        carpet(100, false);
        carpet(20, true);
        pen_brush(paint::Brush::Pencil, 4, false);
        pen_brush(paint::Brush::Pencil, 60, false);
        pen_brush(paint::Brush::Crayon, 24, false);
        pen_brush(paint::Brush::Charcoal, 16, true);
        spirograph_pegs();
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
    std::cout << "pixel scratch matches the hash-map strokes\n";
    return 0;
}
