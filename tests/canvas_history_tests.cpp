// The canvas on its growable block (src/pixel_buffer.hpp) and the tile
// history (document.hpp, Snapshot). Two classes:
//   C1  Image::restride, which moves rows within the one buffer, gives the
//       pixels reset and composite give, for every direction of change on
//       each axis, partial alpha in the image and the fill included;
//   C2  a history that keeps only changed tiles restores exactly the
//       pictures a history of whole snapshots restores, through random
//       checkpoints, edits, edits with no checkpoint, size changes, undo,
//       redo and dropped checkpoints; and it holds less than whole
//       snapshots would.
// Negative controls: the comparison tells apart two images one pixel
// apart, and a reference with another fill differs from the re-stride, so
// neither check passes on a comparison that sees nothing.
#include "document.hpp"
#include "image.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
int failures = 0;

void require(bool value, const char* message) {
    if (!value) {
        ++failures;
        std::cerr << "FAILED: " << message << "\n";
    }
}

struct Random {
    std::uint64_t state = 0x9e3779b97f4a7c15u;
    std::uint32_t next() {
        state = state * 6364136223846793005u + 1442695040888963407u;
        return static_cast<std::uint32_t>(state >> 33);
    }
    int below(int bound) { return static_cast<int>(next() % static_cast<std::uint32_t>(bound)); }
    paint::Color color() {
        const std::uint32_t bits = next();
        // Alpha 0, 255 or between, each often.
        const std::uint8_t alphas[4] = {0, 255, static_cast<std::uint8_t>(bits >> 24), 128};
        return {static_cast<std::uint8_t>(bits), static_cast<std::uint8_t>(bits >> 8),
                static_cast<std::uint8_t>(bits >> 16), alphas[(bits >> 4) & 3u]};
    }
};

bool same(const paint::Image& left, const paint::Image& right) {
    return left.width == right.width && left.height == right.height && left.pixels.size() == right.pixels.size() &&
           std::memcmp(left.pixels.data(), right.pixels.data(), left.pixels.size() * sizeof(paint::Color)) == 0;
}

paint::Image random_image(Random& random, int width, int height) {
    paint::Image image;
    image.reset(width, height, {0, 0, 0, 0});
    for (paint::Color& pixel : image.pixels) {
        pixel = random.color();
    }
    return image;
}

paint::Image rebuilt(const paint::Image& source, int width, int height, paint::Color fill) {
    paint::Image result;
    result.reset(width, height, fill);
    paint::composite(result, source, 0, 0);
    return result;
}

void restride_equals_rebuild() {
    // C1
    Random random;
    const int sizes[][4] = {{40, 30, 70, 30}, {40, 30, 40, 55},  {40, 30, 70, 55}, {70, 55, 40, 30},
                            {70, 55, 20, 55}, {70, 55, 70, 9},   {40, 30, 90, 12}, {90, 12, 15, 80},
                            {1, 1, 300, 200}, {300, 200, 1, 1}, {513, 300, 1030, 600}};
    for (const int* size : sizes) {
        const paint::Image source = random_image(random, size[0], size[1]);
        const paint::Color fill = random.color();
        paint::Image image = source;
        image.restride(size[2], size[3], fill);
        require(same(image, rebuilt(source, size[2], size[3], fill)), "C1 restride equals reset and composite");
        // Control: where the canvas grew there is only fill, and another
        // fill is told apart.
        if (size[2] > size[0] || size[3] > size[1]) {
            paint::Color other = fill;
            other.r = static_cast<std::uint8_t>(other.r ^ 0x80u);
            other.a = 255;
            require(!same(image, rebuilt(source, size[2], size[3], other)), "C1 control: another fill differs");
        }
    }
    // Grown and shrunk again by turns in one buffer: the shrink leaves
    // committed bytes the next growth must not show.
    paint::Image image = random_image(random, 64, 48);
    paint::Image reference = image;
    const int steps[][2] = {{200, 150}, {30, 20}, {180, 160}, {10, 300}, {256, 4}, {128, 128}};
    for (const int* step : steps) {
        const paint::Color fill = random.color();
        image.restride(step[0], step[1], fill);
        reference = rebuilt(reference, step[0], step[1], fill);
        require(same(image, reference), "C1 repeated restride equals repeated rebuild");
    }
}

// The reference history: whole pictures.
struct Reference {
    std::vector<paint::Image> undo, redo;
    paint::Image current;
};

void scribble(Random& random, paint::Image& image) {
    const int x = random.below(image.width), y = random.below(image.height);
    const int w = 1 + random.below(std::min(20, image.width - x));
    const int h = 1 + random.below(std::min(20, image.height - y));
    const paint::Color color = random.color();
    for (int row = y; row < y + h; ++row) {
        for (int column = x; column < x + w; ++column) {
            image.set(column, row, color);
        }
    }
}

void tile_history_restores_exactly() {
    // C2
    Random random;
    paint::Document document;
    document.image = random_image(random, 300, 210);
    Reference reference;
    reference.current = document.image;
    for (int turn = 0; turn < 3000; ++turn) {
        const int action = random.below(20);
        if (action < 7) {
            document.checkpoint();
            reference.undo.push_back(reference.current);
            reference.redo.clear();
            scribble(random, document.image);
            reference.current = document.image;
        } else if (action < 9) {
            // An edit with no checkpoint (a path or curve session's preview).
            scribble(random, document.image);
            reference.current = document.image;
        } else if (action == 9) {
            document.checkpoint();
            reference.undo.push_back(reference.current);
            reference.redo.clear();
            const paint::Color fill = random.color();
            document.image.restride(100 + random.below(300), 80 + random.below(200), fill);
            reference.current = document.image;
        } else if (action < 15) {
            document.undo();
            if (!reference.undo.empty()) {
                reference.redo.push_back(reference.current);
                reference.current = reference.undo.back();
                reference.undo.pop_back();
            }
        } else if (action < 19) {
            document.redo();
            if (!reference.redo.empty()) {
                reference.undo.push_back(reference.current);
                reference.current = reference.redo.back();
                reference.redo.pop_back();
            }
        } else {
            document.drop_checkpoint();
            if (!reference.undo.empty()) {
                reference.undo.pop_back();
            }
        }
        if (!same(document.image, reference.current)) {
            require(false, "C2 the tile history restores the picture whole snapshots restore");
            return;
        }
    }
    // Undo everything: every recorded picture, in order.
    while (!reference.undo.empty()) {
        document.undo();
        reference.current = reference.undo.back();
        reference.undo.pop_back();
        require(same(document.image, reference.current), "C2 undoing to the start restores every picture");
    }
    require(document.undo_history.empty(), "C2 the histories have one length");
    // Control: one pixel apart is told apart.
    paint::Image altered = document.image;
    altered.pixels[altered.pixels.size() / 2].g ^= 1u;
    require(!same(altered, document.image), "C2 control: one pixel apart differs");
}

void tile_history_holds_less() {
    // C2: small edits on a large canvas keep tiles, not canvases.
    Random random;
    paint::Document document;
    document.image = random_image(random, 1024, 768);
    const std::size_t whole = document.image.pixels.size() * sizeof(paint::Color);
    for (int step = 0; step < 20; ++step) {
        document.checkpoint();
        scribble(random, document.image);
    }
    // The top step is whole; the 19 below it hold a few tiles each.
    require(document.history_bytes < whole * 3, "C2 the history holds tiles, not canvases");
    require(document.history_bytes >= whole, "C2 control: the top step is whole");
}
} // namespace

int main() {
    try {
        restride_equals_rebuild();
        tile_history_restores_exactly();
        tile_history_holds_less();
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << "\n";
        return 1;
    }
    if (failures != 0) {
        std::cerr << failures << " checks failed\n";
        return 1;
    }
    std::cout << "canvas history: every check passed\n";
    return 0;
}
