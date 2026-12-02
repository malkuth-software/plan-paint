#pragma once
// The pixel-index hash-map strokes of f374820 (Plan Paint before
// claude/pixel-scratch), copied unchanged apart from their names, for
// tests/pixel_scratch_tests.cpp (pixel-for-pixel comparison) and
// benchmarks/pixel_scratch_benchmark.cpp (time per pointer move, before and
// after): MaterialStroke::segment and material_fill with their
// std::unordered_map FillBoundary, CarpetStroke::segment, and
// SpirographStroke::render for round pens. Not product code.
#include "material.hpp"
#include "paint_tools.hpp"
#include "spirograph.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {
namespace reference {
using paint::Brush;
using paint::Color;
using paint::FillBoundaryPixel;
using paint::Image;
using paint::Ink;
using paint::MaterialSurface;
using paint::PixelCoverage;
using paint::Point;
using paint::RasterSpace;
using paint::Rect;
using paint::SpiroTrace;
using paint::Spirograph;
using paint::equal;
using paint::inside_polygon;
using paint::interpolate_pixel;
using paint::spiro_max_holes;
using FillBoundary = std::unordered_map<int, FillBoundaryPixel>;
std::uint8_t channel(double value) {
    return static_cast<std::uint8_t>(std::clamp(std::round(value), 0.0, 255.0));
}
Color covered_fill_and_stroke(const FillBoundaryPixel& fill, Color stroke, const PixelCoverage& mask) {
    int overlap = 0;
    for (int i = 0; i < 16; ++i) {
        overlap += std::popcount(fill.coverage.bits[i] & mask.bits[i]);
    }
    double stroke_area = mask.count() / 1024.0, fill_area = fill.coverage.count() / 1024.0,
           overlap_area = overlap / 1024.0;
    double stroke_alpha = stroke.a / 255.0, fill_alpha = fill.paint.a / 255.0,
           base_alpha = fill.original.a / 255.0;
    double sw = stroke_alpha * stroke_area;
    double fw = fill_alpha * (fill_area - stroke_alpha * overlap_area);
    double bw = base_alpha * (1 - sw - fw);
    double alpha = sw + fw + bw;
    if (alpha <= 0) {
        return {0, 0, 0, 0};
    }
    return {channel((stroke.r * sw + fill.paint.r * fw + fill.original.r * bw) / alpha),
            channel((stroke.g * sw + fill.paint.g * fw + fill.original.g * bw) / alpha),
            channel((stroke.b * sw + fill.paint.b * fw + fill.original.b * bw) / alpha),
            channel(alpha * 255)};
}
class MaterialStroke {
    struct Pixel {
        Color original;
        double depth = -1e20;
        PixelCoverage coverage;
    };
    std::unordered_map<int, Pixel> pixels_;
    const FillBoundary* fill_boundary_ = nullptr;

  public:
    explicit MaterialStroke(const FillBoundary* boundary = nullptr) : fill_boundary_(boundary) {}
    void segment(Image& image, Point start, Point end, const Ink& ink, RasterSpace space = {});
};
void MaterialStroke::segment(Image& image, Point start, Point end, const Ink& ink, RasterSpace space) {
    MaterialSurface material(ink, ink.brush, space);
    double radius = std::max(0.5, ink.size * 0.5), dx = end.x - start.x, dy = end.y - start.y,
           length2 = dx * dx + dy * dy;
    int top = std::max(0, static_cast<int>(std::floor(std::min(start.y, end.y) - radius - 1)));
    int bottom =
        std::min(image.height - 1, static_cast<int>(std::ceil(std::max(start.y, end.y) + radius + 1)));
    for (int y = top; y <= bottom; ++y) {
        double t0 = 0, t1 = 1;
        if (std::abs(dy) > 1e-10) {
            t0 = std::clamp((y - radius - 1 - start.y) / dy, 0.0, 1.0);
            t1 = std::clamp((y + radius + 1 - start.y) / dy, 0.0, 1.0);
        }
        double x0 = start.x + dx * t0, x1 = start.x + dx * t1;
        int left = std::max(0, static_cast<int>(std::floor(std::min(x0, x1) - radius - 1)));
        int right = std::min(image.width - 1, static_cast<int>(std::ceil(std::max(x0, x1) + radius + 1)));
        for (int x = left; x <= right; ++x) {
            double t = length2 > 1e-15
                           ? std::clamp(((x - start.x) * dx + (y - start.y) * dy) / length2, 0.0, 1.0)
                           : 0;
            double distance = std::hypot(x - start.x - t * dx, y - start.y - t * dy);
            double depth = radius - distance;
            if (depth <= (ink.smooth ? -0.707107 : 0.0)) {
                continue;
            }
            int index = y * image.width + x;
            Pixel& pixel = pixels_[index];
            if (pixel.depth < -1e10) {
                pixel.original = image.pixels[index];
            }
            if (depth <= pixel.depth && pixel.coverage.full()) {
                continue;
            }
            PixelCoverage covered;
            for (int word = 0; word < 16; ++word) {
                covered.bits[word] = UINT64_MAX;
            }
            if (ink.smooth && depth < 0.707107) {
                covered = {};
                // Integrate the continuous swept disk on a shared 32x32 pixel-area grid.
                // Samples are unioned across segments, so overlaps and joins never darken twice.
                for (int sy = 0; sy < 32; ++sy) {
                    for (int sx = 0; sx < 32; ++sx) {
                        double px = x + (sx + 0.5) / 32.0 - 0.5 - start.x;
                        double py = y + (sy + 0.5) / 32.0 - 0.5 - start.y;
                        double projection =
                            length2 > 1e-15 ? std::clamp((px * dx + py * dy) / length2, 0.0, 1.0) : 0;
                        double ex = px - projection * dx, ey = py - projection * dy;
                        if (ex * ex + ey * ey <= radius * radius) {
                            int bit = sy * 32 + sx;
                            covered.bits[bit / 64] |= std::uint64_t{1} << (bit % 64);
                        }
                    }
                }
            }
            PixelCoverage united = pixel.coverage;
            for (int word = 0; word < 16; ++word) {
                united.bits[word] |= covered.bits[word];
            }
            if (united.bits == pixel.coverage.bits && depth <= pixel.depth) {
                continue;
            }
            pixel.depth = std::max(pixel.depth, depth);
            pixel.coverage = united;
            Color color = material.sample(x, y, std::max(0.0, pixel.depth));
            if (fill_boundary_ && (*fill_boundary_).contains(index)) {
                image.pixels[index] = covered_fill_and_stroke((*fill_boundary_).at(index), color, united);
            } else {
                color.a = channel(color.a * united.count() / 1024.0);
                image.pixels[index] = pixel.original;
                image.blend(x, y, color);
            }
        }
    }
}
void material_fill(Image& image, const std::vector<Point>& polygon, const Ink& ink, Brush brush,
                   FillBoundary* boundary = nullptr, RasterSpace space = {});
void material_fill(Image& image, const std::vector<Point>& points, const Ink& ink, Brush brush,
                   FillBoundary* boundary, RasterSpace space) {
    if (points.size() < 3) {
        return;
    }
    double min_x = points[0].x, max_x = min_x, min_y = points[0].y, max_y = min_y;
    for (std::size_t i = 1; i < points.size(); ++i) {
        min_x = std::min(min_x, points[i].x);
        max_x = std::max(max_x, points[i].x);
        min_y = std::min(min_y, points[i].y);
        max_y = std::max(max_y, points[i].y);
    }
    // A small off-canvas border keeps cropping from inventing a pigment rim.
    int left = std::max(-16 * space.scale, static_cast<int>(std::floor(min_x)) - 1);
    int top = std::max(-16 * space.scale, static_cast<int>(std::floor(min_y)) - 1);
    int right = std::min(image.width + 16 * space.scale, static_cast<int>(std::ceil(max_x)) + 1);
    int bottom = std::min(image.height + 16 * space.scale, static_cast<int>(std::ceil(max_y)) + 1);
    int width = right - left, height = bottom - top;
    if (width <= 0 || height <= 0) {
        return;
    }
    std::vector<std::uint16_t> coverage(static_cast<std::size_t>(width) * height, 0);
    std::vector<std::uint8_t> distance(coverage.size(), 0);
    std::vector<PixelCoverage> row_coverage(width);
    std::vector<double> crossings;
    crossings.reserve(points.size());
    for (int row = 0; row < height; ++row) {
        std::fill(row_coverage.begin(), row_coverage.end(), PixelCoverage{});
        for (int sy = 0; sy < 32; ++sy) {
            double y = top + row + (sy + 0.5) / 32.0 - 0.5;
            crossings.clear();
            for (std::size_t i = 0; i < points.size(); ++i) {
                Point a = points[i], b = points[(i + 1) % points.size()];
                if ((a.y > y) != (b.y > y)) {
                    crossings.push_back(a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y));
                }
            }
            std::sort(crossings.begin(), crossings.end());
            for (std::size_t i = 0; i + 1 < crossings.size(); i += 2) {
                int begin = std::max(left, static_cast<int>(std::floor(crossings[i] + 0.5)));
                int end = std::min(right, static_cast<int>(std::ceil(crossings[i + 1] + 0.5)));
                for (int x = begin; x < end; ++x) {
                    std::uint64_t row_mask = 4294967295ULL;
                    if (x - 0.5 < crossings[i] || x + 0.5 > crossings[i + 1]) {
                        row_mask = 0;
                        for (int sx = 0; sx < 32; ++sx) {
                            double sample = x + (sx + 0.5) / 32.0 - 0.5;
                            if (sample >= crossings[i] && sample < crossings[i + 1]) {
                                row_mask |= std::uint64_t{1} << sx;
                            }
                        }
                    }
                    row_coverage[x - left].bits[sy / 2] |= row_mask << ((sy % 2) * 32);
                }
            }
        }
        for (int x = left; x < right; ++x) {
            std::size_t index = static_cast<std::size_t>(row) * width + x - left;
            if (!ink.smooth) {
                bool inside = inside_polygon(points, x, top + row);
                for (int word = 0; word < 16; ++word) {
                    row_coverage[x - left].bits[word] = inside ? UINT64_MAX : 0;
                }
            }
            int count = row_coverage[x - left].count();
            coverage[index] = static_cast<std::uint16_t>(count);
            distance[index] = count ? static_cast<std::uint8_t>(32 * space.scale) : 0;
            if (boundary && count > 0 && count < 1024 && image.contains(x, top + row)) {
                FillBoundaryPixel& pixel = (*boundary)[(top + row) * image.width + x];
                pixel.coverage = row_coverage[x - left];
            }
        }
    }
    // Bounded chamfer distance approximates distance to the wet mask's edge in O(pixels).
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            std::size_t i = static_cast<std::size_t>(y) * width + x;
            int d = distance[i];
            if (x > 0) {
                d = std::min(d, distance[i - 1] + 1);
            }
            if (y > 0) {
                d = std::min(d, distance[i - width] + 1);
            }
            if (x > 0 && y > 0) {
                d = std::min(d, distance[i - width - 1] + 2);
            }
            distance[i] = static_cast<std::uint8_t>(d);
        }
    }
    for (int y = height - 1; y >= 0; --y) {
        for (int x = width - 1; x >= 0; --x) {
            std::size_t i = static_cast<std::size_t>(y) * width + x;
            int d = distance[i];
            if (x + 1 < width) {
                d = std::min(d, distance[i + 1] + 1);
            }
            if (y + 1 < height) {
                d = std::min(d, distance[i + width] + 1);
            }
            if (x + 1 < width && y + 1 < height) {
                d = std::min(d, distance[i + width + 1] + 2);
            }
            distance[i] = static_cast<std::uint8_t>(d);
        }
    }
    MaterialSurface material(ink, brush, space);
    for (int y = std::max(0, top); y < std::min(image.height, bottom); ++y) {
        for (int x = std::max(0, left); x < std::min(image.width, right); ++x) {
            std::size_t i = static_cast<std::size_t>(y - top) * width + x - left;
            if (!coverage[i]) {
                continue;
            }
            Color color = material.sample(x, y, std::max(0.0, distance[i] - 0.5));
            if (boundary && (*boundary).contains(y * image.width + x)) {
                FillBoundaryPixel& pixel = (*boundary).at(y * image.width + x);
                pixel.original = image.get(x, y);
                pixel.paint = color;
            }
            color.a = channel(color.a * coverage[i] / 1024.0);
            image.blend(x, y, color);
        }
    }
}
class CarpetStroke {
    struct Deposit {
        Color original;
        double coverage = 0;
    };
    std::unordered_map<int, Deposit> deposits_;

  public:
    void segment(Image& image, Point a, Point b, double diameter, const Image& tile, double opacity,
                 bool wrap);
};
void CarpetStroke::segment(Image& image, Point a, Point b, double diameter, const Image& tile, double opacity,
                           bool wrap) {
    if (tile.pixels.empty() || image.pixels.empty()) {
        return;
    }
    const double radius = std::max(.5, diameter * .5);
    const int left = static_cast<int>(std::floor(std::min(a.x, b.x) - radius - 1));
    const int right = static_cast<int>(std::ceil(std::max(a.x, b.x) + radius + 1));
    const int top = static_cast<int>(std::floor(std::min(a.y, b.y) - radius - 1));
    const int bottom = static_cast<int>(std::ceil(std::max(a.y, b.y) + radius + 1));
    const double dx = b.x - a.x, dy = b.y - a.y, length = dx * dx + dy * dy;
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            if (!wrap && (x < 0 || y < 0 || x >= image.width || y >= image.height)) {
                continue;
            }
            const double t =
                length > 0 ? std::clamp(((x + .5 - a.x) * dx + (y + .5 - a.y) * dy) / length, 0.0, 1.0) : 0;
            const double coverage =
                std::clamp(radius + .5 - std::hypot(x + .5 - a.x - t * dx, y + .5 - a.y - t * dy), 0.0, 1.0);
            if (coverage <= 0) {
                continue;
            }
            const int px = (x % image.width + image.width) % image.width,
                      py = (y % image.height + image.height) % image.height;
            const int index = py * image.width + px;
            std::pair<std::unordered_map<int, Deposit>::iterator, bool> entry =
                deposits_.try_emplace(index, Deposit{image.get(px, py), 0});
            Deposit& deposit = (*entry.first).second;
            if (coverage <= deposit.coverage) {
                continue;
            }
            deposit.coverage = coverage;
            const Color texture = tile.get(px % tile.width, py % tile.height);
            image.set(px, py,
                      interpolate_pixel(deposit.original, texture, coverage * std::clamp(opacity, 0.0, 1.0)));
        }
    }
}
class SpirographStroke {
    Image scratch_;
    std::array<std::unordered_map<int, Color>, spiro_max_holes> layers_;
    std::array<MaterialStroke, spiro_max_holes> material_;

  public:
    void clear() {
        scratch_ = {};
        for (int i = 0; i < spiro_max_holes; ++i) {
            std::unordered_map<int, Color> released;
            layers_[i].swap(released);
            material_[i] = MaterialStroke();
        }
    }
    Rect render(Image& image, const Image& base, const Spirograph& apparatus,
                const std::vector<SpiroTrace>& traces);
};
Rect SpirographStroke::render(Image& image, const Image& base, const Spirograph& apparatus,
                              const std::vector<SpiroTrace>& traces) {
    if (traces.empty()) {
        return {};
    }
    if (base.width != image.width || base.height != image.height ||
        base.pixels.size() != image.pixels.size()) {
        throw std::invalid_argument("Spirograph stroke base does not match the image");
    }
    if (scratch_.width != image.width || scratch_.height != image.height) {
        clear();
        scratch_.reset(image.width, image.height, {0, 0, 0, 0});
    }
    std::unordered_set<int> affected;
    int left = image.width, top = image.height, right = 0, bottom = 0;
    for (const SpiroTrace& trace : traces) {
        const double margin = trace.width + 2;
        const int x0 = std::clamp(static_cast<int>(std::floor(std::min(trace.start.x, trace.end.x) - margin)),
                                  0, image.width);
        const int y0 = std::clamp(static_cast<int>(std::floor(std::min(trace.start.y, trace.end.y) - margin)),
                                  0, image.height);
        const int x1 = std::clamp(static_cast<int>(std::ceil(std::max(trace.start.x, trace.end.x) + margin)),
                                  0, image.width);
        const int y1 = std::clamp(static_cast<int>(std::ceil(std::max(trace.start.y, trace.end.y) + margin)),
                                  0, image.height);
        if (x1 <= x0 || y1 <= y0) {
            continue;
        }
        std::unordered_map<int, Color>& layer = layers_.at(trace.peg);
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const int index = y * image.width + x;
                const std::unordered_map<int, Color>::const_iterator found = layer.find(index);
                scratch_.pixels[index] = found == layer.end() ? Color{0, 0, 0, 0} : (*found).second;
            }
        }
        const Ink ink = apparatus.peg_ink(trace.peg);
        // The reference keeps only the round pen (the old material stroke);
        // the scripted strokes load only round pens.
        if (ink.brush != Brush::Round) {
            throw std::logic_error("the reference spirograph draws round pens only");
        }
        material_[trace.peg].segment(scratch_, trace.start, trace.end, ink);
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const int index = y * image.width + x;
                const Color color = scratch_.pixels[index];
                const std::unordered_map<int, Color>::const_iterator previous = layer.find(index);
                if (color.a && (previous == layer.end() || !equal((*previous).second, color))) {
                    layer[index] = color;
                    affected.insert(index);
                }
            }
        }
        left = std::min(left, x0);
        top = std::min(top, y0);
        right = std::max(right, x1);
        bottom = std::max(bottom, y1);
    }
    for (int index : affected) {
        const int x = index % image.width, y = index / image.width;
        image.pixels[index] = base.pixels[index];
        for (const std::unordered_map<int, Color>& layer : layers_) {
            const std::unordered_map<int, Color>::const_iterator found = layer.find(index);
            if (found != layer.end()) {
                image.blend(x, y, (*found).second);
            }
        }
    }
    return {left, top, std::max(0, right - left), std::max(0, bottom - top)};
}
} // namespace reference
} // namespace
