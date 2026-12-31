#include "import_codecs.hpp"
#if defined(RAINSTAR_GUI_DRAWING)
#include <gui_forms/resources/vector_drawing/vector_drawing.hpp>
#endif
#include "codecs.hpp"
#include "conv.hpp"
#include "raster.hpp"
#include "text.hpp"
#include <algorithm>
#include <avif/avif.h>
#include <cmath>
#include <cstring>
#include <memory>
#include <span>
#include <vector>
#include <mutex>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <stxlib/text.hpp>
#include <stxlib/xml.hpp>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#endif
namespace paint {
namespace {
const char* animation_error =
    "Animation containers are not supported. Open a sprite sheet in Atlas to edit and step through frames.";
std::uint32_t big32(const std::uint8_t* data) {
    return (std::uint32_t(data[0]) << 24) | (std::uint32_t(data[1]) << 16) | (std::uint32_t(data[2]) << 8) |
           data[3];
}
#ifdef __APPLE__
struct IsoBox {
    const std::uint8_t* type = nullptr;
    std::size_t payload = 0;
    std::size_t end = 0;
};
bool next_iso_box(const std::uint8_t* bytes, std::size_t container_end, std::size_t& offset, IsoBox& box) {
    if (offset > container_end || container_end - offset < 8) {
        return false;
    }
    const std::size_t start = offset;
    std::uint64_t length = big32(bytes + start);
    std::size_t header = 8;
    if (length == 1) {
        if (container_end - start < 16) {
            return false;
        }
        length = (std::uint64_t(big32(bytes + start + 8)) << 32) | big32(bytes + start + 12);
        header = 16;
    } else if (length == 0) {
        length = container_end - start;
    }
    if (length < header || length > container_end - start) {
        return false;
    }
    box = {bytes + start + 4, start + header, start + static_cast<std::size_t>(length)};
    offset = box.end;
    return true;
}
bool heif_dimensions(const std::uint8_t* bytes, std::size_t size, int& maximum) {
    bool found_extent = false;
    std::size_t top_offset = 0;
    while (top_offset < size) {
        IsoBox top;
        if (!next_iso_box(bytes, size, top_offset, top)) {
            return false;
        }
        if (std::memcmp(top.type, "meta", 4) != 0 || top.end - top.payload < 4) {
            continue;
        }
        std::size_t meta_offset = top.payload + 4;
        while (meta_offset < top.end) {
            IsoBox meta_child;
            if (!next_iso_box(bytes, top.end, meta_offset, meta_child)) {
                return false;
            }
            if (std::memcmp(meta_child.type, "iprp", 4) != 0) {
                continue;
            }
            std::size_t iprp_offset = meta_child.payload;
            while (iprp_offset < meta_child.end) {
                IsoBox iprp_child;
                if (!next_iso_box(bytes, meta_child.end, iprp_offset, iprp_child)) {
                    return false;
                }
                if (std::memcmp(iprp_child.type, "ipco", 4) != 0) {
                    continue;
                }
                std::size_t ipco_offset = iprp_child.payload;
                while (ipco_offset < iprp_child.end) {
                    IsoBox property;
                    if (!next_iso_box(bytes, iprp_child.end, ipco_offset, property)) {
                        return false;
                    }
                    if (std::memcmp(property.type, "ispe", 4) != 0) {
                        continue;
                    }
                    if (property.end - property.payload < 12) {
                        return false;
                    }
                    const std::uint32_t width = big32(bytes + property.payload + 4);
                    const std::uint32_t height = big32(bytes + property.payload + 8);
                    if (!image_size_admitted(width, height)) {
                        return false;
                    }
                    maximum = std::max(maximum, static_cast<int>(std::max(width, height)));
                    found_extent = true;
                }
            }
        }
    }
    return found_extent;
}
bool heif_brand(const std::uint8_t* brand) {
    static const char accepted[][5] = {"heic", "heix", "hevc", "hevx", "heim", "heis", "hevm", "hevs"};
    for (std::size_t index = 0; index < std::size(accepted); ++index) {
        if (std::memcmp(brand, accepted[index], 4) == 0) {
            return true;
        }
    }
    return false;
}
bool heif_signature(const void* data, std::size_t size) {
    if (size < 16) {
        return false;
    }
    const std::uint8_t* bytes = static_cast<const std::uint8_t*>(data);
    const std::uint32_t box_size = big32(bytes);
    if (box_size < 16 || box_size > size || std::memcmp(bytes + 4, "ftyp", 4) != 0) {
        return false;
    }
    if (heif_brand(bytes + 8)) {
        return true;
    }
    for (std::size_t offset = 16; offset + 4 <= box_size; offset += 4) {
        if (heif_brand(bytes + offset)) {
            return true;
        }
    }
    return false;
}
void unpremultiply(Image& image) {
    for (std::size_t i = 0; i < image.pixels.size(); ++i) {
        Color& c = image.pixels[i];
        if (!c.a) {
            c = {0, 0, 0, 0};
        } else if (c.a < 255) {
            c.r = static_cast<std::uint8_t>(std::min(255, (int(c.r) * 255 + c.a / 2) / c.a));
            c.g = static_cast<std::uint8_t>(std::min(255, (int(c.g) * 255 + c.a / 2) / c.a));
            c.b = static_cast<std::uint8_t>(std::min(255, (int(c.b) * 255 + c.a / 2) / c.a));
        }
    }
}
#endif
} // namespace
void reject_animation(const std::uint8_t* data, std::size_t size) {
    const unsigned char png[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size >= 8 && std::memcmp(data, png, 8) == 0) {
        // APNG requires acTL before the first IDAT, so the walk ends at IDAT
        // (or IEND). Bytes after the image data are not chunks: many tools
        // append metadata or padding after IEND, and walking into it rejected
        // ordinary PNGs as "truncated".
        std::size_t offset = 8;
        while (offset + 12 <= size) {
            const std::uint8_t* type = data + offset + 4;
            if (std::memcmp(type, "IDAT", 4) == 0 || std::memcmp(type, "IEND", 4) == 0) {
                return;
            }
            std::size_t length = big32(data + offset);
            if (length > size - offset - 12) {
                throw std::runtime_error("PNG chunk is truncated.");
            }
            if (std::memcmp(type, "acTL", 4) == 0) {
                throw std::runtime_error(animation_error);
            }
            offset += length + 12;
        }
    }
}
bool is_avif(const void* data, std::size_t size) {
    avifROData raw{static_cast<const std::uint8_t*>(data), size};
    return avifPeekCompatibleFileType(&raw) == AVIF_TRUE;
}
Image decode_avif(const void* data, std::size_t size) {
    std::unique_ptr<avifDecoder, void (*)(avifDecoder*)> decoder(avifDecoderCreate(), avifDecoderDestroy);
    if (!decoder) {
        throw std::runtime_error("Could not allocate AVIF decoder.");
    }
    (*decoder).maxThreads = 4;
    (*decoder).imageSizeLimit = static_cast<std::uint32_t>(image_max_pixels);
    (*decoder).imageDimensionLimit = static_cast<std::uint32_t>(image_max_side);
    (*decoder).imageCountLimit = 1;
    (*decoder).allowProgressive = AVIF_FALSE;
    (*decoder).ignoreExif = AVIF_TRUE;
    (*decoder).ignoreXMP = AVIF_TRUE;
    avifResult result = avifDecoderSetIOMemory(decoder.get(), static_cast<const std::uint8_t*>(data), size);
    if (result == AVIF_RESULT_OK) {
        result = avifDecoderParse(decoder.get());
    }
    if (result != AVIF_RESULT_OK) {
        throw std::runtime_error(std::string("AVIF: ") + avifResultToString(result));
    }
    if ((*decoder).imageCount != 1) {
        throw std::runtime_error(animation_error);
    }
    result = avifDecoderNextImage(decoder.get());
    if (result != AVIF_RESULT_OK) {
        throw std::runtime_error(std::string("AVIF: ") + avifResultToString(result));
    }
    const avifImage& source = *(*decoder).image;
    if (!image_size_admitted(source.width, source.height)) {
        throw std::runtime_error("AVIF dimensions are invalid or exceed the canvas limit.");
    }
    Image image;
    image.reset(static_cast<int>(source.width), static_cast<int>(source.height), {0, 0, 0, 0});
    avifRGBImage rgb{};
    avifRGBImageSetDefaults(&rgb, &source);
    rgb.depth = 8;
    rgb.format = AVIF_RGB_FORMAT_RGBA;
    rgb.alphaPremultiplied = AVIF_FALSE;
    rgb.pixels = reinterpret_cast<std::uint8_t*>(image.pixels.data());
    rgb.rowBytes = image.width * 4;
    result = avifImageYUVToRGB(&source, &rgb);
    if (result != AVIF_RESULT_OK) {
        throw std::runtime_error(std::string("AVIF color conversion: ") + avifResultToString(result));
    }
    if (source.transformFlags & AVIF_TRANSFORM_CLAP) {
        avifCropRect crop{};
        avifDiagnostics diagnostics{};
        if (!avifCropRectFromCleanApertureBox(&crop, &source.clap, source.width, source.height,
                                              &diagnostics)) {
            throw std::runtime_error("AVIF has an invalid clean aperture.");
        }
        image = cropped(image, {static_cast<int>(crop.x), static_cast<int>(crop.y),
                                static_cast<int>(crop.width), static_cast<int>(crop.height)});
    }
    if (source.transformFlags & AVIF_TRANSFORM_IROT) {
        image = rotate_quarter(image, (4 - source.irot.angle) % 4);
    }
    if (source.transformFlags & AVIF_TRANSFORM_IMIR) {
        image = flipped(image, source.imir.axis == 1);
    }
    return image;
}
#if defined(RAINSTAR_GUI_DRAWING)
namespace {
std::string_view svg_view(const stxlib::TextView text) {
    const std::string_view result = text.empty() ? std::string_view() : std::string_view(text.data(), text.count());
    return result;
}
std::string_view svg_local_name(const std::string_view name) {
    const std::size_t colon = name.find(':');
    const std::string_view result = colon == std::string_view::npos ? name : name.substr(colon + 1);
    return result;
}
bool svg_css_space(char value) {
    return value == ' ' || value == '\t' || value == '\r' || value == '\n' || value == '\f';
}
bool svg_css_has_filter(std::string_view text) {
    constexpr std::string_view property = "filter";
    for (std::size_t offset = 0; offset + property.size() <= text.size(); ++offset) {
        if (offset != 0 && text[offset - 1] != ';' && text[offset - 1] != '{' &&
            !svg_css_space(text[offset - 1])) {
            continue;
        }
        bool matches = true;
        for (std::size_t index = 0; index < property.size(); ++index) {
            char value = text[offset + index];
            if (value >= 'A' && value <= 'Z') {
                value = static_cast<char>(value - 'A' + 'a');
            }
            matches = matches && value == property[index];
        }
        if (!matches) {
            continue;
        }
        std::size_t colon = offset + property.size();
        while (colon < text.size() && svg_css_space(text[colon])) {
            ++colon;
        }
        if (colon < text.size() && text[colon] == ':') {
            return true;
        }
    }
    return false;
}
// The bounds the SVG source is read and written under (stxlib::xml, lenient
// mode: one DOCTYPE read, only its internal general entities taking effect,
// expanded as plain text with no nesting (Illustrator's &ns_svg;);
// processing instructions skipped, CDATA as text, mixed content kept,
// version 1.1 read as 1.0, the encoding label unchecked). The source is
// at most 16 MB (read_image_bytes); nesting 128 and 100,000 elements as
// SECURITY_AUDIT_2026-09-19.md states. 256 attributes per element bounds the
// reader's duplicate-attribute scan; the document-wide 200,000 is counted in
// inspect_svg. All entity expansions together add at most 1 MB.
stxlib::xml::Limits svg_xml_limits() {
    stxlib::xml::Limits limits{};
    limits.maximum_input_bytes = 16000000;
    limits.maximum_depth = 128;
    limits.maximum_elements = 100000;
    limits.maximum_attributes_per_element = 256;
    limits.maximum_name_bytes = 1024;
    limits.maximum_value_bytes = 16000000;
    limits.maximum_expansion_bytes = 1000000;
    return limits;
}
const char* const svg_filter_error = "This SVG uses filters, or a mask Plan Paint cannot draw, which Plan Paint "
                                     "does not render. Export it as PNG in its source application to preserve "
                                     "those effects.";
// The reader's refusal as the message the user sees.
[[noreturn]] void throw_svg_read_failure(const stxlib::xml::ReadFailure& failure) {
    const stxlib::xml::Error error = failure.error;
    if (error == stxlib::xml::Error::out_of_memory) {
        throw std::bad_alloc();
    }
    if (error == stxlib::xml::Error::depth_exceeded || error == stxlib::xml::Error::element_limit_exceeded) {
        throw std::runtime_error("SVG structure exceeds the safe element or nesting limit.");
    }
    if (error == stxlib::xml::Error::attribute_limit_exceeded) {
        throw std::runtime_error("SVG structure exceeds the safe attribute limit.");
    }
    const std::string_view name = svg_view(stxlib::xml::error_name(error));
    std::string message = "SVG could not be parsed (";
    message.append(name.data(), name.size());
    message += " at line " + std::to_string(failure.position.line) + ", column " +
               std::to_string(failure.position.column) + ").";
    throw std::runtime_error(message);
}
// Every element in document order (the flat document's node order, so no
// recursion): raster images and filters are refused, in elements,
// attributes and style text, and the document's attributes are counted.
void inspect_svg(const stxlib::xml::Document& document) {
    std::size_t attribute_total = 0;
    std::string style_text;
    for (std::size_t index = 0; index < document.node_count(); ++index) {
        const stxlib::xml::NodeRef node{static_cast<stxlib::u32>(index)};
        if (!document.is_element(node)) {
            continue;
        }
        const std::string_view name = svg_local_name(svg_view(document.name(node)));
        if (name == "image") {
            throw std::runtime_error(
                "SVG raster image elements are disabled: an image inside an SVG could read local files. "
                "Replace the image element with vector artwork.");
        }
        if (name == "filter") {
            throw std::runtime_error(svg_filter_error);
        }
        if (name == "style") {
            // All of the element's text, joined: a comment between two runs
            // must not split a property name.
            style_text.clear();
            stxlib::Optional<stxlib::xml::NodeRef> child = document.first_child(node);
            while (child.present()) {
                const stxlib::xml::NodeRef child_node = *child.value();
                if (!document.is_element(child_node)) {
                    style_text += svg_view(document.text(child_node));
                }
                child = document.next_sibling(child_node);
            }
            if (svg_css_has_filter(style_text)) {
                throw std::runtime_error(svg_filter_error);
            }
        }
        const std::size_t attribute_count = document.attribute_count(node);
        for (std::size_t attribute = 0; attribute < attribute_count; ++attribute) {
            if (++attribute_total > 200000) {
                throw std::runtime_error("SVG structure exceeds the safe attribute limit.");
            }
            const std::string_view key = svg_local_name(svg_view(document.attribute_name(node, attribute)));
            const std::string_view value = svg_view(document.attribute_value(node, attribute));
            if ((key == "filter" && value != "none" && !value.empty()) ||
                (key == "style" && svg_css_has_filter(value))) {
                throw std::runtime_error(svg_filter_error);
            }
        }
    }
}
// The inspected document as the SVG reader reads it: stxlib::xml's compact mixed
// form (no declaration, no added newlines or indentation), every text and
// attribute value escaped again, nothing the DOCTYPE declared.
std::string prepare_svg(const stxlib::xml::Document& document, const stxlib::xml::Limits& limits) {
    stxlib::xml::WriteOptions options{};
    options.indent_spaces = 0;
    options.declaration = false;
    options.allow_mixed_content = true;
    stxlib::Utf8String prepared;
    stxlib::xml::Writer writer(prepared, options, limits);
    writer.copy(document, document.root());
    const stxlib::xml::Error error = writer.finish();
    if (error == stxlib::xml::Error::out_of_memory) {
        throw std::bad_alloc();
    }
    if (error != stxlib::xml::Error::none) {
        throw std::runtime_error("SVG could not be prepared for reading.");
    }
    const std::string_view text = svg_view(prepared.view());
    std::string result(text);
    return result;
}
} // namespace
#endif
// SVG import: the source read and inspected by stxlib::xml (its limits and
// refusals above), then drawn by GUI.Forms' VectorDrawing (stx_svg, in
// bounded memory, in place of LunaSVG) from the prepared text. Masks are
// drawn, and text from the bundled faces. stx_svg does not draw patterns or
// markers; the file is imported without them and what was dropped is recorded in the source's
// diagnostics (SvgSource::dropped), which the editor shows, so nothing
// disappears silently. Raster images and filters stay refused
// (inspect_svg), and so does a mask the drawing cannot hold (one used
// inside its own content, or bounding-box content units on a group), which
// VectorDrawing::has_filters counts as a filter.
std::shared_ptr<const SvgSource> load_svg_source(const std::string& path, bool retain_raster) {
#if defined(RAINSTAR_GUI_DRAWING)
    std::vector<std::uint8_t> bytes = read_image_bytes(path, 16000000);
    const stxlib::xml::Limits limits = svg_xml_limits();
    const char* const data = bytes.empty() ? nullptr : reinterpret_cast<const char*>(bytes.data());
    const stxlib::xml::ReadResult read =
        stxlib::xml::read(stxlib::View<char>(data, bytes.size()), limits, stxlib::xml::ReadMode::lenient);
    const stxlib::xml::ReadFailure* const failure = read.error();
    if (failure != nullptr) {
        throw_svg_read_failure(*failure);
    }
    const stxlib::xml::Document& document = *read.document();
    inspect_svg(document);
    const std::string prepared = prepare_svg(document, limits);
    const gui_forms::VectorReadResult drawn =
        gui_forms::VectorDrawing::read(std::as_bytes(std::span<const char>(prepared.data(), prepared.size())));
    if (drawn.drawing == nullptr) {
        if (drawn.error == "out_of_memory") {
            throw std::bad_alloc();
        }
        throw std::runtime_error("SVG could not be read (" + drawn.error + ").");
    }
    const gui_forms::VectorDrawing& drawing = *drawn.drawing;
    if (drawing.has_filters()) {
        throw std::runtime_error(svg_filter_error);
    }
    if (drawing.has_images()) {
        throw std::runtime_error("SVG raster images are not supported. Export it as PNG in its source "
                                 "application to preserve them.");
    }
    const gui_forms::Size intrinsic = drawing.intrinsic_size();
    const double intrinsic_width = intrinsic.width;
    const double intrinsic_height = intrinsic.height;
    if (!std::isfinite(intrinsic_width) || !std::isfinite(intrinsic_height) || intrinsic_width <= 0 ||
        intrinsic_height <= 0 || intrinsic_width > gui_forms::maximum_vector_raster_side ||
        intrinsic_height > gui_forms::maximum_vector_raster_side ||
        !image_size_admitted(static_cast<std::int64_t>(std::ceil(intrinsic_width)),
                             static_cast<std::int64_t>(std::ceil(intrinsic_height)))) {
        // Admitted exactly as it can be drawn: the rasterizer's side limit and the canvas's size
        // rule, so an SvgSource that exists always rasterizes.
        throw std::runtime_error("SVG dimensions are invalid or exceed the canvas limit.");
    }
    const std::shared_ptr<SvgSource> source = std::make_shared<SvgSource>();
    (*source).drawing_ = drawn.drawing;
    if (drawing.skipped_content()) {
        (*source).dropped = drawing.skipped_summary();
    }
    (*source).width = intrinsic_width;
    (*source).height = intrinsic_height;
    if (retain_raster) {
        (*source).original = rasterize_svg(*source);
    }
    return source;
#else
    static_cast<void>(path);
    static_cast<void>(retain_raster);
    throw std::runtime_error("SVG import needs the GUI.Forms build of Plan Paint.");
#endif
}
bool svg_source_matches(const IconFrame& frame) {
    if (!frame.svg_source) { return false; }
    const Image& original = (*frame.svg_source).original;
    return !original.pixels.empty() && frame.image.width == original.width && frame.image.height == original.height &&
        std::equal(frame.image.pixels.begin(), frame.image.pixels.end(), original.pixels.begin(), original.pixels.end(), equal);
}
Image rasterize_svg(const SvgSource& source, int width, int height) {
#if defined(RAINSTAR_GUI_DRAWING)
    if (!source.drawing_ || !std::isfinite(source.width) || !std::isfinite(source.height) || source.width <= 0 ||
        source.height <= 0) {
        throw std::runtime_error("SVG source is unavailable or invalid.");
    }
    if (width <= 0) { width = static_cast<int>(std::ceil(source.width)); }
    if (height <= 0) { height = static_cast<int>(std::ceil(source.height)); }
    if (!image_size_admitted(width, height) || static_cast<std::uint32_t>(width) > gui_forms::maximum_vector_raster_side ||
        static_cast<std::uint32_t>(height) > gui_forms::maximum_vector_raster_side) {
        throw std::runtime_error("SVG size exceeds the rasterizer's limit.");   // before any buffer is made
    }
    const std::uint32_t pixel_width = static_cast<std::uint32_t>(width);
    const std::uint32_t pixel_height = static_cast<std::uint32_t>(height);
    std::vector<std::byte> pixels(static_cast<std::size_t>(pixel_width) * pixel_height * 4U);
    if (!(*source.drawing_).rasterize(pixel_width, pixel_height, gui_forms::VectorColours{}, pixels)) {
        throw std::runtime_error("SVG size exceeds the rasterizer's limit.");
    }
    // Premultiplied BGRA to the straight RGBA of Plan Paint's images.
    Image image;
    image.reset(width, height, {0, 0, 0, 0});
    for (std::size_t index = 0; index < image.pixels.size(); ++index) {
        const unsigned blue = std::to_integer<unsigned>(pixels[index * 4U]);
        const unsigned green = std::to_integer<unsigned>(pixels[index * 4U + 1U]);
        const unsigned red = std::to_integer<unsigned>(pixels[index * 4U + 2U]);
        const unsigned alpha = std::to_integer<unsigned>(pixels[index * 4U + 3U]);
        if (alpha == 0U) { continue; }
        const unsigned half = alpha / 2U;
        image.pixels[index] = Color{static_cast<std::uint8_t>(std::min(255U, (red * 255U + half) / alpha)),
                                    static_cast<std::uint8_t>(std::min(255U, (green * 255U + half) / alpha)),
                                    static_cast<std::uint8_t>(std::min(255U, (blue * 255U + half) / alpha)),
                                    static_cast<std::uint8_t>(alpha)};
    }
    return image;
#else
    static_cast<void>(source);
    static_cast<void>(width);
    static_cast<void>(height);
    throw std::runtime_error("SVG import needs the GUI.Forms build of Plan Paint.");
#endif
}
Image rasterize_svg(const std::string& path, int width, int height) {
    return rasterize_svg(*load_svg_source(path, false), width, height);
}
Image decode_native_heif(const void* data, std::size_t size) {
#ifdef __APPLE__
    if (!heif_signature(data, size)) {
        throw std::runtime_error("The selected HEIC/HEIF file does not contain a recognized HEVC image.");
    }
    int maximum = 0;
    if (!heif_dimensions(static_cast<const std::uint8_t*>(data), size, maximum)) {
        throw std::runtime_error("HEIF structure or dimensions are invalid or exceed the canvas limit.");
    }
    CFDataRef encoded =
        CFDataCreate(kCFAllocatorDefault, static_cast<const UInt8*>(data), static_cast<CFIndex>(size));
    if (!encoded) {
        throw std::runtime_error("Could not allocate HEIF import data.");
    }
    CGImageSourceRef source = CGImageSourceCreateWithData(encoded, nullptr);
    CFRelease(encoded);
    if (!source) {
        throw std::runtime_error("This macOS installation could not decode the HEIC/HEIF image.");
    }
    const std::size_t count = CGImageSourceGetCount(source);
    const std::size_t index = CGImageSourceGetPrimaryImageIndex(source);
    if (count == 0 || index >= count) {
        CFRelease(source);
        throw std::runtime_error("The HEIF container has no decodable primary image.");
    }
    CFNumberRef max_size = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &maximum);
    if (!max_size) {
        CFRelease(source);
        throw std::runtime_error("Could not allocate HEIF decode limits.");
    }
    const void* keys[] = {kCGImageSourceCreateThumbnailFromImageAlways,
                          kCGImageSourceCreateThumbnailWithTransform, kCGImageSourceThumbnailMaxPixelSize};
    const void* values[] = {kCFBooleanTrue, kCFBooleanTrue, max_size};
    CFDictionaryRef options =
        CFDictionaryCreate(kCFAllocatorDefault, keys, values, 3, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    if (!options) {
        CFRelease(max_size);
        CFRelease(source);
        throw std::runtime_error("Could not allocate HEIF decode options.");
    }
    CGImageRef decoded = CGImageSourceCreateThumbnailAtIndex(source, index, options);
    CFRelease(options);
    CFRelease(max_size);
    CGImageSourceRemoveCacheAtIndex(source, index);
    CFRelease(source);
    if (!decoded) {
        throw std::runtime_error("macOS ImageIO could not rasterize this HEIC/HEIF image.");
    }
    try {
        const std::size_t width = CGImageGetWidth(decoded);
        const std::size_t height = CGImageGetHeight(decoded);
        if (!image_size_admitted(static_cast<std::int64_t>(width), static_cast<std::int64_t>(height))) {
            throw std::runtime_error("Decoded HEIF dimensions exceed the canvas limit.");
        }
        Image image;
        image.reset(static_cast<int>(width), static_cast<int>(height), {0, 0, 0, 0});
        CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        if (!space) {
            throw std::runtime_error("Could not allocate the HEIF color space.");
        }
        CGContextRef context = CGBitmapContextCreate(
            image.pixels.data(), image.width, image.height, 8, image.width * 4, space,
            static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedLast) | kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(space);
        if (!context) {
            throw std::runtime_error("Could not allocate the HEIF raster surface.");
        }
        CGContextDrawImage(context, CGRectMake(0, 0, image.width, image.height), decoded);
        CGContextRelease(context);
        CGImageRelease(decoded);
        unpremultiply(image);
        return image;
    } catch (...) {
        CGImageRelease(decoded);
        throw;
    }
#else
    static_cast<void>(data);
    static_cast<void>(size);
    throw std::runtime_error(
        "HEIC/HEIF import uses macOS ImageIO. On this platform, convert the image to PNG first.");
#endif
}
} // namespace paint
