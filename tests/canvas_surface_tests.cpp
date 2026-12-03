#include "canvas_surface.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>
namespace {
void require(bool value, const char* message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}
// Flat runs, hard edges, translucent and transparent pixels, and a ramp:
// the shapes the canvas holds.
paint::Image document(int width, int height) {
    paint::Image image;
    image.reset(width, height, {255, 255, 255, 255});
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (x > width / 2) {
                image.set(x, y, {static_cast<std::uint8_t>(x * 9), static_cast<std::uint8_t>(y * 5), 90, 255});
            }
            if (x > 4 && x < 15 && y > 3 && y < 12) {
                image.set(x, y, {200, 30, 40, 255});
            }
            if (y == height - 3) {
                image.set(x, y, {20, 120, 220, static_cast<std::uint8_t>(x * 6)});
            }
            if (x == 2 && y > 6) {
                image.set(x, y, {0, 0, 0, 0});
            }
        }
    }
    return image;
}
bool same(const paint::WarpSample& a, const paint::WarpSample& b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}
// Outside the half-pixel footprint the surface is transparent, and it
// passes through every pixel. (Its equality with stx_conv's Surface was
// reported once by benchmarks/conv_compare, archived in deprecated_code J10.)
void surface_passes_through_pixels() {
    const paint::Image image = document(41, 29);
    paint::CanvasSurface canvas;
    canvas.build(image);
    for (int j = -3; j < image.height * 7 - 3; ++j) {
        for (int i = -3; i < image.width * 7 - 3; ++i) {
            const paint::Point position{i / 7.0 - 0.0625, j / 7.0 - 0.0625};
            if (position.x < -0.5 || position.y < -0.5 || position.x >= image.width - 0.5 ||
                position.y >= image.height - 0.5) {
                require(same(canvas.sample_components(position), {}), "outside the footprint is transparent");
            }
        }
    }
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            // Premultiplied pixels keep no colour where they keep no opacity.
            const paint::Color want = image.get(x, y).a == 0 ? paint::Color{0, 0, 0, 0} : image.get(x, y);
            require(paint::equal(canvas.sample({static_cast<double>(x), static_cast<double>(y)}), want),
                    "the surface passes through every pixel");
        }
    }
}
// An edit recompiles only the rows holding a changed pixel; the result is a
// fresh build of the edited picture, bit for bit, and samples more than four
// pixels from the edit are unchanged.
void local_update_is_exact() {
    const paint::Image before = document(53, 37);
    paint::Image after = before;
    for (int i = 0; i < 14; ++i) {
        after.set(20 + i, 15 + i / 3, {240, 160, 20, 255});
        after.set(20 + i, 16 + i / 3, {240, 160, 20, 200});
    }
    after.set(0, 0, {1, 2, 3, 4});
    after.set(52, 36, {9, 9, 9, 255});
    paint::CanvasSurface edited;
    edited.build(before);
    paint::CanvasSurface original;
    original.build(before);
    edited.update(after, {20, 15, 14, 7});
    edited.update(after, {0, 0, 1, 1});
    edited.update(after, {52, 36, 5, 5});
    paint::CanvasSurface fresh;
    fresh.build(after);
    for (int j = -3; j < after.height * 5 - 3; ++j) {
        for (int i = -3; i < after.width * 5 - 3; ++i) {
            const paint::Point position{i / 5.0 + 0.03, j / 5.0 + 0.03};
            require(same(edited.sample_components(position), fresh.sample_components(position)),
                    "a local update equals a fresh build, bit for bit");
            const bool near_stroke = position.x > 20 - 4 && position.x < 34 + 3 && position.y > 15 - 4 &&
                                     position.y < 21 + 3;
            const bool near_corner = (position.x < 4 && position.y < 4) || (position.x > 48 && position.y > 32);
            if (!near_stroke && !near_corner) {
                require(same(edited.sample_components(position), original.sample_components(position)),
                        "samples beyond the surface's reach of an edit are unchanged");
            }
        }
    }
}
// Any area of a frame renders the bytes the whole frame has there.
void areas_render_like_the_whole_frame() {
    const paint::Image image = document(64, 48);
    paint::CanvasSurface surface;
    surface.build(image);
    const double c = std::cos(0.35) / 1.7, s = std::sin(0.35) / 1.7;
    const paint::CanvasSurface::TargetMap map{c, s, -6.25, -s, c, 9.5};
    const int columns = 300, rows = 240;
    std::vector<paint::Color> whole(static_cast<std::size_t>(columns) * rows, paint::Color{1, 2, 3, 4});
    std::vector<paint::Color> parts(whole.size(), paint::Color{5, 6, 7, 8});
    const paint::CanvasSurface::Frame whole_frame{whole.data(), columns, rows, static_cast<std::size_t>(columns)};
    const paint::CanvasSurface::Frame parts_frame{parts.data(), columns, rows, static_cast<std::size_t>(columns)};
    surface.render(map, whole_frame, 0, 0, columns, rows);
    surface.render(map, parts_frame, 0, 0, columns, 100);
    surface.render(map, parts_frame, 0, 100, 37, rows - 100);
    surface.render(map, parts_frame, 37, 100, columns - 37, rows - 100);
    for (std::size_t i = 0; i < whole.size(); ++i) {
        require(paint::equal(whole[i], parts[i]), "an area renders as the whole frame does");
    }
}
// Frame pixel (x, y) as stxlib::conv's affine preview forms it on a map
// whose columns are its lines (|vy| > |vx|): the composited transfer
// (include/stxlib/conv.hpp; transfer.cpp, affine_composited_state), not the
// 2D field's value at the pixel's centre. Pass 1 reads each source row r at
// the point of the pixel's frame column where v = r, its u clamped to the
// row; pass 2 compiles those row values as a 1D field along v and reads it
// at the pixel's v. The two differ wherever admission acts (hard edges,
// opacity steps), by more than a level at some pixels. Straight 8-bit as a
// transfer encodes: colour clamped to [0, alpha], then divided.
paint::Color composited_preview(const paint::CanvasSurface& surface, const paint::CanvasSurface::TargetMap& map,
                                int x, int y) {
    require(std::abs(map.vy) > std::abs(map.vx), "the fixture map runs its lines along frame columns");
    constexpr std::size_t lanes = 4;
    const std::size_t rows = static_cast<std::size_t>(surface.height());
    const double cx = x + 0.5, cy = y + 0.5;
    std::vector<double> line(rows * lanes, 0.0);
    for (std::size_t row = 0; row < rows; ++row) {
        const double along = (static_cast<double>(row) - map.vx * cx - map.v0) / map.vy;
        const double u = std::clamp(map.ux * cx + map.uy * along + map.u0, 0.0, surface.width() - 1.0);
        const paint::WarpSample value = surface.sample_components({u, static_cast<double>(row)});
        line[row * lanes] = value.r;
        line[row * lanes + 1] = value.g;
        line[row * lanes + 2] = value.b;
        line[row * lanes + 3] = value.a;
    }
    stxlib::OperationResult<stxlib::conv::LineField> made =
        stxlib::conv::LineField::make(rows, lanes, stxlib::conv::FieldOptions{});
    require(made.succeeded(), "the column field is made");
    stxlib::conv::LineField column = std::move(made).take_value();
    const stxlib::conv::LineSamples samples{stxlib::View<double>(line.data(), line.size()), rows, lanes, lanes};
    require(column.compile(samples).succeeded(), "the column field compiles");
    double values[4] = {};
    const double v = map.vx * cx + map.vy * cy + map.v0;
    require(column.evaluate(v, stxlib::MutableView<double>(values)).succeeded(), "the column field evaluates");
    const double alpha = std::clamp(values[3], 0.0, 1.0);
    if (alpha < 0.5 / 255.0) {
        return paint::Color{0, 0, 0, 0};
    }
    const paint::Color result{
        static_cast<std::uint8_t>(std::round(255.0 * std::clamp(values[0], 0.0, alpha) / alpha)),
        static_cast<std::uint8_t>(std::round(255.0 * std::clamp(values[1], 0.0, alpha) / alpha)),
        static_cast<std::uint8_t>(std::round(255.0 * std::clamp(values[2], 0.0, alpha) / alpha)),
        static_cast<std::uint8_t>(std::round(255.0 * alpha))};
    return result;
}
// The render is the field's preview transfer masked at the footprint: a
// frame pixel whose centre maps outside [-0.5, width - 0.5) x [-0.5,
// height - 0.5) is transparent, and inside it agrees with the composited
// preview above to one 8-bit level (the transfer rounds its own encoding).
// The 2D field's sample() is not the contract on a rotation: the composited
// transfer equals its bytes on most pixels only. An unbuilt surface renders
// a transparent area.
void render_masks_the_footprint() {
    const paint::Image image = document(37, 26);
    paint::CanvasSurface surface;
    surface.build(image);
    const double c = std::cos(-0.6) / 2.3, s = std::sin(-0.6) / 2.3;
    // The frame's centre (80, 75) maps near the picture's (18, 12.5), so the
    // whole footprint, 37 x 26 pixels magnified 2.3 times, lies inside it.
    const paint::CanvasSurface::TargetMap map{c, s, 7.75, -s, c, -34.0};
    const int columns = 160, rows = 150;
    std::vector<paint::Color> frame(static_cast<std::size_t>(columns) * rows, paint::Color{9, 9, 9, 9});
    surface.render(map, {frame.data(), columns, rows, static_cast<std::size_t>(columns)}, 0, 0, columns, rows);
    std::size_t inside = 0, outside = 0;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            const double cx = x + 0.5, cy = y + 0.5;
            const paint::Point position{map.ux * cx + map.uy * cy + map.u0, map.vx * cx + map.vy * cy + map.v0};
            const paint::Color pixel = frame[static_cast<std::size_t>(y) * columns + x];
            if (position.x < -0.5 || position.y < -0.5 || position.x >= image.width - 0.5 ||
                position.y >= image.height - 0.5) {
                require(paint::equal(pixel, {0, 0, 0, 0}), "beyond the footprint the frame is transparent");
                ++outside;
                continue;
            }
            const paint::Color want = composited_preview(surface, map, x, y);
            require(std::abs(pixel.a - want.a) <= 1, "the frame's opacity is the surface's");
            if (want.a >= 16) {
                require(std::abs(pixel.r - want.r) <= 1 && std::abs(pixel.g - want.g) <= 1 &&
                            std::abs(pixel.b - want.b) <= 1,
                        "the frame's colour is the surface's");
            }
            if (pixel.a == 0) {
                require(paint::equal(pixel, {0, 0, 0, 0}), "a frame pixel without opacity keeps no colour");
            }
            ++inside;
        }
    }
    const double footprint = 37.0 * 26.0 * 2.3 * 2.3;
    require(std::abs(static_cast<double>(inside) - footprint) < 0.02 * footprint && outside > 2000,
            "the frame covers the footprint and beyond");
    paint::CanvasSurface unbuilt;
    std::vector<paint::Color> blank(64, paint::Color{9, 9, 9, 9});
    unbuilt.render(map, {blank.data(), 8, 8, 8}, 2, 2, 4, 4);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const bool in_area = x >= 2 && x < 6 && y >= 2 && y < 6;
            const paint::Color want = in_area ? paint::Color{0, 0, 0, 0} : paint::Color{9, 9, 9, 9};
            require(paint::equal(blank[static_cast<std::size_t>(y) * 8 + x], want),
                    "an unbuilt surface clears only the area");
        }
    }
}
void sizes_are_checked() {
    paint::CanvasSurface surface;
    paint::Image narrow;
    narrow.reset(1, 9);
    bool refused = false;
    try {
        surface.build(narrow);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    require(refused && !surface.ready(), "a picture under 2 x 2 pixels has no surface");
    paint::Image large;
    large.reset(2049, 2049);
    refused = false;
    try {
        surface.build(large);
    } catch (const std::length_error&) {
        refused = true;
    }
    require(refused && !surface.ready(), "a picture over the limit has no surface");
    paint::Image small;
    small.reset(2, 2, {10, 20, 30, 255});
    surface.build(small);
    require(surface.ready() && paint::equal(surface.sample({1, 1}), {10, 20, 30, 255}), "2 x 2 pixels build");
}
} // namespace
int main() {
    try {
        surface_passes_through_pixels();
        local_update_is_exact();
        areas_render_like_the_whole_frame();
        render_masks_the_footprint();
        sizes_are_checked();
        std::cout << "Canvas surface: pass-through, exact local updates, area renders, the "
                     "footprint mask and size limits passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
