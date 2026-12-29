#pragma once
#include "pixel_buffer.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace paint {
// The one size rule of a picture. What the editor can make and hold (Image::reset, resize, the
// canvas handles, the model tools) every decoder admits, so each picture it makes it can read
// back: a saved file, a recovery snapshot, a reload.
inline constexpr int image_max_side = 32768;
inline constexpr std::int64_t image_max_pixels = 100000000;
[[nodiscard]] constexpr bool image_size_admitted(std::int64_t width, std::int64_t height) {
    return width >= 1 && height >= 1 && width <= image_max_side && height <= image_max_side &&
           width * height <= image_max_pixels;
}
// Color is defined with the pixel buffer (pixel_buffer.hpp).
bool equal(Color left, Color right);
// `color` blended over `back` (Image::blend's rule).
Color blended(Color back, Color color);
struct Point {
    double x = 0.0;
    double y = 0.0;
};
struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};
struct Lab {
    double l = 0.0;
    double a = 0.0;
    double b = 0.0;
};
Lab to_oklab(Color color);
Color from_oklab(Lab lab);
std::string to_hex(Color color);
bool from_hex(const std::string& text, Color& color);

// Straight-alpha sRGB RGBA, rows contiguous. Bounds validated on reset.
// Replacement is prepared before publication; allocation failure preserves the image.
struct Image {
    int width = 0;
    int height = 0;
    PixelBuffer pixels;
    void reset(int new_width, int new_height, Color fill = {255, 255, 255, 255});
    // The canvas made `new_width` x `new_height` where its pixels lie, its
    // top-left corner kept: the same pixels as reset(new_width, new_height,
    // fill) with the old image composited at (0, 0), so each kept pixel is
    // blended over `fill`. Rows move within the one buffer (later rows
    // first when they widen), and the buffer grows or gives back chunks;
    // no second canvas is made. Bounds as reset; allocation failure
    // preserves the image.
    void restride(int new_width, int new_height, Color fill);
    bool contains(int x, int y) const;
    Color get(int x, int y) const;
    void set(int x, int y, Color color);
    void blend(int x, int y, Color color);
};
static_assert(sizeof(Color) == 4);
Image cropped(const Image& source, Rect bounds);
void composite(Image& destination, const Image& source, int x, int y);
} // namespace paint
