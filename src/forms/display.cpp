#include "forms/drag_trace.hpp"
#include "localization.hpp"
#include "forms/display.hpp"
#include "forms/editor.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace paint::forms {
static void publish_pixels(const Image& source, gui_forms::RasterCanvas& canvas, Rect damage) {
    const int width = source.width, height = source.height;
    std::shared_ptr<gui_drawing::Bitmap> bitmap = canvas.bitmap.read();
    bool replacement = !bitmap || (*bitmap).width() != static_cast<unsigned>(width) ||
                       (*bitmap).height() != static_cast<unsigned>(height);
    if (replacement) {
        bitmap = std::make_shared<gui_drawing::Bitmap>(width, height);
    }
    if (replacement || damage.w <= 0 || damage.h <= 0) {
        damage = {0, 0, width, height};
    }
    int right = std::clamp(damage.x + damage.w, 0, width);
    int bottom = std::clamp(damage.y + damage.h, 0, height);
    damage.x = std::clamp(damage.x, 0, width);
    damage.y = std::clamp(damage.y, 0, height);
    damage.w = right - damage.x;
    damage.h = bottom - damage.y;
    if (damage.w <= 0 || damage.h <= 0) {
        return;
    }
    gui_drawing::BitmapEditView edit = (*bitmap).begin_edit({damage.x, damage.y, damage.w, damage.h});
    for (int y = 0; y < damage.h; ++y) {
        std::byte* row = edit.writable_data + static_cast<std::size_t>(y) * edit.row_bytes;
        for (int x = 0; x < damage.w; ++x) {
            const int sx = x + damage.x;
            const int sy = y + damage.y;
            Color color = source.pixels[static_cast<std::size_t>(sy) * source.width + sx];
            // Rounded premultiplication p = (channel * alpha + 127) / 255.
            row[x * 4] = static_cast<std::byte>((color.b * color.a + 127U) / 255U);
            row[x * 4 + 1] = static_cast<std::byte>((color.g * color.a + 127U) / 255U);
            row[x * 4 + 2] = static_cast<std::byte>((color.r * color.a + 127U) / 255U);
            row[x * 4 + 3] = static_cast<std::byte>(color.a);
        }
    }
    static_cast<void>((*bitmap).commit_edit(edit.token));
    if (replacement) {
        canvas.bitmap = bitmap;
        if (canvas.last_resource_error() != gui_forms::ImageResourceError::none) {
            throw std::runtime_error(tr("the-image-exceeds-the-window-s", "The image exceeds the window's display resource budget"));
        }
    } else if (!canvas.synchronize_bitmap()) {
        throw std::runtime_error(tr("canvas-resource-synchronization-failed", "Canvas resource synchronization failed"));
    }
}
void publish_image(const Image& source, gui_forms::RasterCanvas& canvas, Rect damage) {
    publish_pixels(source, canvas, damage);
}
void publish_image(const Image& source, PaintCanvas& canvas, Rect damage) {
    PAINT_SCOPE(trace_scope, "publish image");
    const Image& shown = canvas.superimposed_source(source, damage);
    canvas.publish_pixels(shown, damage);
    canvas.publish_source(shown, damage);
}
const Image& PaintCanvas::superimposed_source(const Image& source, Rect damage) {
    const std::shared_ptr<Editor> editor = editor_.lock();
    if (!editor) {
        return source;
    }
    const Document& document = (*editor).document;
    const bool placing = document.selection.active && document.selection.superimpose;
    if (!placing && !document.superimposed.active) {
        return source;
    }
    const Image& overlay = placing ? document.selection.image : document.superimposed.image;
    const int overlay_x = placing ? document.selection.x : document.superimposed.x;
    const int overlay_y = placing ? document.selection.y : document.superimposed.y;
    Rect area{0, 0, source.width, source.height};
    const bool whole = damage.w <= 0 || damage.h <= 0 || superimposed_view_.width != source.width ||
                       superimposed_view_.height != source.height;
    if (whole) {
        superimposed_view_ = source;
    } else {
        const int right = std::clamp(damage.x + damage.w, 0, source.width);
        const int bottom = std::clamp(damage.y + damage.h, 0, source.height);
        area.x = std::clamp(damage.x, 0, source.width);
        area.y = std::clamp(damage.y, 0, source.height);
        area.w = right - area.x;
        area.h = bottom - area.y;
        for (int y = area.y; y < bottom; ++y) {
            const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(source.width);
            std::copy(source.pixels.begin() + static_cast<std::ptrdiff_t>(row + area.x),
                      source.pixels.begin() + static_cast<std::ptrdiff_t>(row + right),
                      superimposed_view_.pixels.begin() + static_cast<std::ptrdiff_t>(row + area.x));
        }
    }
    superimpose_onto(superimposed_view_, overlay, overlay_x, overlay_y, (*editor).superimpose_look, area);
    return superimposed_view_;
}
// The common opaque case needs neither premultiplication nor an alpha
// count adjustment. Reduce a block without early exits so the compiler
// can vectorize both channel orders. Mixed blocks use the exact scan.
static bool unchanged_opaque(const Color* source, const std::byte* previous, bool bgra) {
    unsigned differences = 0;
    for (int i = 0; i < 32; ++i) {
        const Color color = source[i];
        differences |= color.a ^ 255U;
        differences |= (bgra ? color.b : color.r) ^ std::to_integer<unsigned>(previous[i * 4]);
        differences |= color.g ^ std::to_integer<unsigned>(previous[i * 4 + 1]);
        differences |= (bgra ? color.r : color.b) ^ std::to_integer<unsigned>(previous[i * 4 + 2]);
        differences |= 255U ^ std::to_integer<unsigned>(previous[i * 4 + 3]);
    }
    return differences == 0;
}
void PaintCanvas::publish_pixels(const Image& source, Rect damage) {
    PAINT_SCOPE(trace_scope, "publish pixels");
    if (source.width <= 0 || source.height <= 0) { return; }
    const gui_forms::LiveSurfacePixelFormat format = gui_forms::native_live_surface_pixel_format();
    gui_forms::LiveSurfaceFrame previous = display_surface_ ? (*display_surface_).acquire_latest()
                                                          : gui_forms::LiveSurfaceFrame{};
    bool replacement = !previous || previous.width() != static_cast<unsigned>(source.width) ||
                       previous.height() != static_cast<unsigned>(source.height);
    if (replacement || damage.w <= 0 || damage.h <= 0) {
        damage = {0, 0, source.width, source.height};
    }
    const int right = std::clamp(damage.x + damage.w, 0, source.width);
    const int bottom = std::clamp(damage.y + damage.h, 0, source.height);
    damage.x = std::clamp(damage.x, 0, source.width);
    damage.y = std::clamp(damage.y, 0, source.height);
    damage.w = right - damage.x;
    damage.h = bottom - damage.y;
    if (damage.w <= 0 || damage.h <= 0) { return; }
    std::size_t translucent = replacement ? 0 : translucent_pixels_;
    const bool bgra = format == gui_forms::LiveSurfacePixelFormat::bgra32_premultiplied_srgb;
    bool changed = replacement;
    // The bounds of the pixels that really changed (a caller may name the
    // whole picture, as refresh does): only they are written, published and
    // repainted, so a brush stroke damages its own few pixels.
    int changed_left = right;
    int changed_top = bottom;
    int changed_right = damage.x;
    int changed_bottom = damage.y;
#if defined(PLAN_PAINT_DRAG_TRACE)
    drag_trace::pixels(static_cast<std::size_t>(damage.w) * damage.h, 0U);
#endif
    {
        PAINT_SCOPE(scan, "compare pixels");
        for (int y = damage.y; y < bottom; ++y) {
            const std::byte* row = replacement ? nullptr : previous.pixels().data() + y * previous.row_bytes();
            const Color* colors = source.pixels.data() + static_cast<std::size_t>(y) * source.width;
            for (int x = damage.x; x < right; ++x) {
                if (row && (x - damage.x) % 32 == 0 && right - x >= 32 &&
                    unchanged_opaque(colors + x, row + x * 4, bgra)) {
                    x += 31;
                    continue;
                }
                const Color color = colors[x];
                if (!replacement) {
                    const std::byte* pixel = row + x * 4;
                    if (pixel[3] != std::byte{255}) { --translucent; }
                    const bool differs = pixel[0] != static_cast<std::byte>(((bgra ? color.b : color.r) * color.a + 127U) / 255U) ||
                        pixel[1] != static_cast<std::byte>((color.g * color.a + 127U) / 255U) ||
                        pixel[2] != static_cast<std::byte>(((bgra ? color.r : color.b) * color.a + 127U) / 255U) ||
                        pixel[3] != static_cast<std::byte>(color.a);
                    if (differs) {
                        changed = true;
                        changed_left = std::min(changed_left, x);
                        changed_right = std::max(changed_right, x + 1);
                        changed_top = std::min(changed_top, y);
                        changed_bottom = std::max(changed_bottom, y + 1);
                    }
                }
                if (color.a != 255) { ++translucent; }
            }
        }
    }
    if (!changed) { return; }
    if (!replacement) {
        damage = {changed_left, changed_top, changed_right - changed_left, changed_bottom - changed_top};
    }
    const bool opaque = translucent == 0;
    if (replacement || previous.opaque() != opaque) {
        display_surface_ = gui_forms::LiveSurface::create({static_cast<unsigned>(source.width),
            static_cast<unsigned>(source.height), format, gui_forms::default_live_surface_buffer_count, opaque});
        replacement = true;
        damage = {0, 0, source.width, source.height};
    }
    gui_forms::LiveSurfaceWriteLease write = (*display_surface_).try_acquire_write(!replacement);
    // A held native read lease must never make an editing update disappear.
    if (!write) {
        display_surface_ = gui_forms::LiveSurface::create({static_cast<unsigned>(source.width),
            static_cast<unsigned>(source.height), format, gui_forms::default_live_surface_buffer_count, opaque});
        write = (*display_surface_).try_acquire_write();
        damage = {0, 0, source.width, source.height};
    }
    if (!write) { throw std::runtime_error(tr("canvas-resource-synchronization-failed", "Canvas resource synchronization failed")); }
#if defined(PLAN_PAINT_DRAG_TRACE)
    drag_trace::pixels(0U, static_cast<std::size_t>(damage.w) * damage.h);
#endif
    PAINT_SCOPE(publish, "convert and publish");
    for (int y = damage.y; y < damage.y + damage.h; ++y) {
        std::byte* row = write.pixels().data() + y * write.row_bytes();
        for (int x = damage.x; x < damage.x + damage.w; ++x) {
            const Color color = source.get(x, y);
            row[x * 4] = static_cast<std::byte>(((bgra ? color.b : color.r) * color.a + 127U) / 255U);
            row[x * 4 + 1] = static_cast<std::byte>((color.g * color.a + 127U) / 255U);
            row[x * 4 + 2] = static_cast<std::byte>(((bgra ? color.r : color.b) * color.a + 127U) / 255U);
            row[x * 4 + 3] = static_cast<std::byte>(color.a);
        }
    }
    static_cast<void>(write.publish({static_cast<double>(damage.x), static_cast<double>(damage.y),
        static_cast<double>(damage.w), static_cast<double>(damage.h)}));
    translucent_pixels_ = translucent;
    // The viewport conversion redoes only what changed since it last ran.
    if (replacement || viewport_dirty_.w <= 0 || viewport_dirty_.h <= 0) {
        viewport_dirty_ = replacement ? Rect{0, 0, source.width, source.height} : damage;
    } else {
        const int dirty_right = std::max(viewport_dirty_.x + viewport_dirty_.w, damage.x + damage.w);
        const int dirty_bottom = std::max(viewport_dirty_.y + viewport_dirty_.h, damage.y + damage.h);
        viewport_dirty_.x = std::min(viewport_dirty_.x, damage.x);
        viewport_dirty_.y = std::min(viewport_dirty_.y, damage.y);
        viewport_dirty_.w = dirty_right - viewport_dirty_.x;
        viewport_dirty_.h = dirty_bottom - viewport_dirty_.y;
    }
    invalidate(gui_forms::Dirty::semantics);
    if (replacement || std::abs(view_angle) > 1e-10) {
        invalidate(gui_forms::Dirty::paint);
        return;
    }
    // The changed pixels on screen, a unit wider for the edges' rounding.
    const gui_forms::Rect shown = RasterCanvas::bitmap_to_client({damage.x, damage.y, damage.w, damage.h});
    invalidate(gui_forms::Rect{shown.x - 1, shown.y - 1, shown.width + 2, shown.height + 2});
}
} // namespace paint::forms
