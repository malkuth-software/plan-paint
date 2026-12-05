// Time per pointer move for the strokes the pixel scratch changed, before
// (tests/pixel_scratch_reference.hpp: the pixel-index hash maps of f374820)
// and after (src/pixel_scratch.hpp). Each case replays one scripted stroke of
// --moves pointer moves (default 400) on a 2048 x 1536 canvas, --rounds times
// (default 5), and prints the best round:
//
//   <case> before <ns per move> after <ns per move> ratio <before / after>
//
// Cases: the material brush at radius 10 and 50, the carpet at diameter 20
// and 100, the pencil (a dry pen brush) at size 4 and 60, and the spirograph with four pens (24 half-pixel traces per pen
// per move). For the integrator to run by hand; not a test.
#include "pixel_scratch_reference.hpp"
#include "material.hpp"
#include "paint_tools.hpp"
#include "spirograph.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numbers>
#include <string>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
const paint::Color paper{245, 241, 235, 255};
int moves = 400;
int rounds = 5;

std::vector<paint::Point> path(double step) {
    std::vector<paint::Point> points;
    for (int i = 0; i <= moves; ++i) {
        const double t = i * step / 600.0;
        points.push_back({1024 + 600 * std::cos(t) + 0.1 * i, 768 + 400 * std::sin(1.3 * t)});
    }
    return points;
}

template <typename Stroke>
double material_round(int radius) {
    paint::Ink ink;
    ink.size = 2 * radius;
    ink.primary = {40, 90, 160, 220};
    const std::vector<paint::Point> points = path(10);
    double best = 0;
    for (int round = 0; round < rounds; ++round) {
        paint::Image image;
        image.reset(2048, 1536, paper);
        Stroke stroke;
        const Clock::time_point begin = Clock::now();
        for (std::size_t i = 1; i < points.size(); ++i) {
            stroke.segment(image, points[i - 1], points[i], ink);
        }
        const double ns = std::chrono::duration<double, std::nano>(Clock::now() - begin).count() / moves;
        best = round == 0 || ns < best ? ns : best;
    }
    return best;
}

template <typename Stroke>
double carpet_round(double diameter) {
    paint::Image tile;
    tile.reset(23, 17, {90, 60, 40, 255});
    const std::vector<paint::Point> points = path(10);
    double best = 0;
    for (int round = 0; round < rounds; ++round) {
        paint::Image image;
        image.reset(2048, 1536, paper);
        Stroke stroke;
        const Clock::time_point begin = Clock::now();
        for (std::size_t i = 1; i < points.size(); ++i) {
            stroke.segment(image, points[i - 1], points[i], diameter, tile, .7, false);
        }
        const double ns = std::chrono::duration<double, std::nano>(Clock::now() - begin).count() / moves;
        best = round == 0 || ns < best ? ns : best;
    }
    return best;
}

template <typename Stroke>
double pen_round(int size) {
    paint::Ink ink;
    paint::select_brush(ink, paint::Brush::Pencil);
    ink.size = size;
    ink.primary = {50, 45, 60, 255};
    const std::vector<paint::Point> points = path(10);
    double best = 0;
    for (int round = 0; round < rounds; ++round) {
        paint::Image image;
        image.reset(2048, 1536, paper);
        Stroke stroke;
        const Clock::time_point begin = Clock::now();
        for (std::size_t i = 1; i < points.size(); ++i) {
            stroke.segment(image, points[i - 1], points[i], ink, false, false);
        }
        const double ns = std::chrono::duration<double, std::nano>(Clock::now() - begin).count() / moves;
        best = round == 0 || ns < best ? ns : best;
    }
    return best;
}

template <typename Stroke>
double spirograph_round() {
    paint::Spirograph apparatus;
    const std::array<int, 4> widths{1, 3, 6, 2};
    for (int peg = 0; peg < 4; ++peg) {
        apparatus.pegs[static_cast<std::size_t>(peg)].ink = {static_cast<std::uint8_t>(40 * peg), 80, 170, 255};
        apparatus.pegs[static_cast<std::size_t>(peg)].width = widths[static_cast<std::size_t>(peg)];
    }
    std::vector<std::vector<paint::SpiroTrace>> script;
    for (int move = 0; move < moves; ++move) {
        std::vector<paint::SpiroTrace> traces;
        for (int step = 0; step < 24; ++step) {
            for (int peg = 0; peg < 4; ++peg) {
                const double r = 300 + 80 * peg;
                const double a = (move * 24 + step) * 0.5 / r, b = (move * 24 + step + 1) * 0.5 / r;
                traces.push_back({{1024 + r * std::cos(a), 768 + r * std::sin(a)},
                                  {1024 + r * std::cos(b), 768 + r * std::sin(b)},
                                  apparatus.pegs[static_cast<std::size_t>(peg)].ink,
                                  widths[static_cast<std::size_t>(peg)],
                                  peg});
            }
        }
        script.push_back(traces);
    }
    double best = 0;
    for (int round = 0; round < rounds; ++round) {
        paint::Image base;
        base.reset(2048, 1536, paper);
        paint::Image image = base;
        Stroke stroke;
        const Clock::time_point begin = Clock::now();
        for (const std::vector<paint::SpiroTrace>& traces : script) {
            stroke.render(image, base, apparatus, traces);
        }
        const double ns = std::chrono::duration<double, std::nano>(Clock::now() - begin).count() / moves;
        best = round == 0 || ns < best ? ns : best;
    }
    return best;
}

void report(const char* name, double before, double after) {
    std::printf("%s before %.0f after %.0f ratio %.2f\n", name, before, after, after > 0 ? before / after : 0.0);
}
} // namespace

int main(int argc, char** argv) {
    for (int index = 1; index + 1 < argc; index += 2) {
        const int value = std::atoi(argv[index + 1]);
        if (value <= 0) {
            std::fprintf(stderr, "options: --moves N --rounds R\n");
            return 1;
        }
        if (std::strcmp(argv[index], "--moves") == 0) {
            moves = value;
        } else if (std::strcmp(argv[index], "--rounds") == 0) {
            rounds = value;
        } else {
            std::fprintf(stderr, "options: --moves N --rounds R\n");
            return 1;
        }
    }
    report("material-r10", material_round<reference::MaterialStroke>(10), material_round<paint::MaterialStroke>(10));
    report("material-r50", material_round<reference::MaterialStroke>(50), material_round<paint::MaterialStroke>(50));
    report("carpet-d20", carpet_round<reference::CarpetStroke>(20), carpet_round<paint::CarpetStroke>(20));
    report("carpet-d100", carpet_round<reference::CarpetStroke>(100), carpet_round<paint::CarpetStroke>(100));
    report("pencil-4", pen_round<reference::DynamicBrushStroke>(4), pen_round<paint::DynamicBrushStroke>(4));
    report("pencil-60", pen_round<reference::DynamicBrushStroke>(60), pen_round<paint::DynamicBrushStroke>(60));
    report("spirograph-4", spirograph_round<reference::SpirographStroke>(), spirograph_round<paint::SpirographStroke>());
    return 0;
}
