#include "forms/picture_print.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
namespace paint::forms {
PictureSheets::PictureSheets(Image picture) : picture_(std::move(picture)) {}
gui_forms::Size PictureSheets::sheet() const {
    const gui_forms::Size size{std::max(1.0, picture_.width / picture_print_scale),
                               std::max(1.0, picture_.height / picture_print_scale)};
    return size;
}
std::size_t PictureSheets::sheet_count() const {
    return picture_.width > 0 && picture_.height > 0 ? 1U : 0U;
}
bool PictureSheets::render_sheet(std::size_t sheet_index, double scale, gui_forms::HostImage& image) {
    if (sheet_index != 0U || picture_.width <= 0 || picture_.height <= 0 || !(scale > 0.0)) {
        return false;
    }
    const gui_forms::Size logical = sheet();
    const double wide = std::ceil(logical.width * scale);
    const double high = std::ceil(logical.height * scale);
    if (wide * high > static_cast<double>(gui_forms::HostImage::maximum_pixels)) {
        return false;
    }
    const std::uint32_t width = static_cast<std::uint32_t>(std::max(1.0, wide));
    const std::uint32_t height = static_cast<std::uint32_t>(std::max(1.0, high));
    image.width = width;
    image.height = height;
    image.row_bytes = static_cast<std::uint64_t>(width) * 4U;
    image.pixels.assign(static_cast<std::size_t>(image.row_bytes) * height, std::byte{0});
    for (std::uint32_t y = 0; y < height; ++y) {
        const int source_y = std::min(picture_.height - 1, static_cast<int>(static_cast<std::uint64_t>(y) * picture_.height / height));
        for (std::uint32_t x = 0; x < width; ++x) {
            const int source_x = std::min(picture_.width - 1, static_cast<int>(static_cast<std::uint64_t>(x) * picture_.width / width));
            const Color pixel = picture_.get(source_x, source_y);
            // Straight alpha onto white: opaque premultiplied BGRA.
            const unsigned alpha = pixel.a;
            const unsigned blue = (pixel.b * alpha + 255U * (255U - alpha) + 127U) / 255U;
            const unsigned green = (pixel.g * alpha + 255U * (255U - alpha) + 127U) / 255U;
            const unsigned red = (pixel.r * alpha + 255U * (255U - alpha) + 127U) / 255U;
            const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(image.row_bytes) +
                                   static_cast<std::size_t>(x) * 4U;
            image.pixels[at] = static_cast<std::byte>(blue);
            image.pixels[at + 1U] = static_cast<std::byte>(green);
            image.pixels[at + 2U] = static_cast<std::byte>(red);
            image.pixels[at + 3U] = std::byte{255};
        }
    }
    return true;
}
} // namespace paint::forms
