#pragma once

// Windows comparison build only. The committed rectangle always uses the
// document renderer. The lab varies where its *temporary* pixels live.
#if defined(PLAN_PAINT_PREVIEW_LAB) && defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdlib>
#include <cstdio>

namespace paint::forms {
// Single active pointer gesture per editor. Read process CPU only at the
// two boundaries. The external observer also records one-second samples.
struct PreviewMeasurement final {
    unsigned moves{}, grants{}, canvas_paints{}, canvas_frames{}, popup_frames{}, retained_frames{}, failures{};
    bool running{};
    std::chrono::steady_clock::time_point start{};
    std::uint64_t cpu{};

    static std::uint64_t cpu_time() {
        FILETIME created{}, exited{}, kernel{}, user{};
        if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) { return 0; }
        return ((static_cast<std::uint64_t>(kernel.dwHighDateTime) << 32) | kernel.dwLowDateTime) +
               ((static_cast<std::uint64_t>(user.dwHighDateTime) << 32) | user.dwLowDateTime);
    }
    void begin() {
        *this = {};
        start = std::chrono::steady_clock::now();
        cpu = cpu_time();
        running = true;
    }
    void finish() {
        if (!running) { return; }
        running = false;
        const std::uint64_t end = cpu_time();
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::fprintf(stderr, "rectangle,%u,%u,%u,%u,%u,%u,%u,%.6f,%.6f\n",
                     moves, grants, canvas_paints, retained_frames, canvas_frames, popup_frames, failures,
                     seconds, end >= cpu ? static_cast<double>(end - cpu) / 10000000.0 : 0.0);
        std::fflush(stderr);
    }
};

// The lab launches one editor on the UI thread per process.
inline PreviewMeasurement measurement;

enum class PreviewPath { retained, canvas, popup };

inline PreviewPath preview_path() {
    static const char* const choice = std::getenv("PLAN_PAINT_PREVIEW");
    if (choice && std::strcmp(choice, "canvas") == 0) { return PreviewPath::canvas; }
    if (choice && std::strcmp(choice, "popup") == 0) { return PreviewPath::popup; }
    return PreviewPath::retained;
}

// A nonactivating, owned window. The DIB and DC live for one gesture,
// including its changes of direction. The OS copies the image synchronously.
// Never borrow the desktop framebuffer or route input through the popup.
// The popup goes out opaque (ULW_OPAQUE): it carries the composed sheet
// under its clip, never a per-pixel-alpha buffer for the compositor to
// blend (owner, 2026-12-04: our buffers go out opaque).
class RectanglePlane final {
  public:
    RectanglePlane() = default;
    RectanglePlane(const RectanglePlane&) = delete;
    RectanglePlane& operator=(const RectanglePlane&) = delete;
    ~RectanglePlane() {
        if (popup_) { DestroyWindow(popup_); }
        clear_bitmap();
        if (dc_) { DeleteDC(dc_); }
    }

    std::shared_ptr<gui_forms::LiveSurface> frame;

    bool draw_canvas(const Image& image) {
        const unsigned width = static_cast<unsigned>(image.width);
        const unsigned height = static_cast<unsigned>(image.height);
        const gui_forms::LiveSurfacePixelFormat format = gui_forms::native_live_surface_pixel_format();
        if (!frame || (*frame).snapshot().description.width != width ||
            (*frame).snapshot().description.height != height) {
            frame = gui_forms::LiveSurface::create({width, height, format,
                gui_forms::default_live_surface_buffer_count, true});
        }
        if (!frame) { return false; }
        gui_forms::LiveSurfaceWriteLease write = (*frame).try_acquire_write();
        if (!write) { return false; }
        const bool bgra = format == gui_forms::LiveSurfacePixelFormat::bgra32_premultiplied_srgb;
        for (unsigned y = 0; y < height; ++y) {
            const Color* source = image.pixels.data() + static_cast<std::size_t>(y) * width;
            std::byte* row = write.pixels().data() + y * write.row_bytes();
            for (unsigned x = 0; x < width; ++x) {
                const Color c = source[x];
                if (c.a != 255) { return false; }
                row[4 * x] = static_cast<std::byte>(bgra ? c.b : c.r);
                row[4 * x + 1] = static_cast<std::byte>(c.g);
                row[4 * x + 2] = static_cast<std::byte>(bgra ? c.r : c.b);
                row[4 * x + 3] = std::byte{255};
            }
        }
        return write.publish({0, 0, static_cast<double>(width), static_cast<double>(height)}) != 0;
    }

    bool show(PaintCanvas& canvas, const Image& image, double scale) {
        if (!popup_) {
            owner_ = GetActiveWindow();
            if (!owner_ || GetWindowThreadProcessId(owner_, nullptr) != GetCurrentThreadId()) { return false; }
            popup_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT,
                L"STATIC", L"Rectangle preview", WS_POPUP, 0, 0, 1, 1, owner_, nullptr, nullptr, nullptr);
            if (!popup_) { return false; }
            dc_ = CreateCompatibleDC(nullptr);
            if (!dc_) { return false; }
        }
        if (GetActiveWindow() != owner_) { return false; }
        const gui_forms::Rect sheet = canvas.bitmap_to_client({0, 0, image.width, image.height});
        const gui_forms::Rect clip = gui_forms::Rect::intersection(sheet, canvas.client_rectangle());
        if (clip.empty() || !(scale > 0) || !(sheet.width > 0 && sheet.height > 0)) { return false; }
        const gui_forms::Point origin = canvas.point_to_window({0, 0});
        const double left = std::ceil((origin.x + clip.x) * scale);
        const double top = std::ceil((origin.y + clip.y) * scale);
        const double w = std::floor((origin.x + clip.right()) * scale) - left;
        const double h = std::floor((origin.y + clip.bottom()) * scale) - top;
        if (!(w >= 1 && h >= 1 && w * h <= 16777216 && std::abs(left) < 1e7 && std::abs(top) < 1e7)) {
            return false;
        }
        const int width = static_cast<int>(w), height = static_cast<int>(h);
        if (!prepare(width, height)) { return false; }
        POINT destination{static_cast<LONG>(left), static_cast<LONG>(top)};
        if (!ClientToScreen(owner_, &destination)) { return false; }
        const double dx = image.width / (sheet.width * scale), dy = image.height / (sheet.height * scale);
        const double sx = left + 0.5 - (origin.x + sheet.x) * scale;
        const double sy = top + 0.5 - (origin.y + sheet.y) * scale;
        // Every pixel is the composed sheet's final, opaque colour (an
        // antialiased edge included), so the compositor copies rather than
        // blends. A translucent sheet falls back to the retained path.
        for (int y = 0; y < height; ++y) {
            const int iy = std::clamp(static_cast<int>((sy + y) * dy), 0, image.height - 1);
            const std::size_t row = static_cast<std::size_t>(iy) * image.width;
            for (int x = 0; x < width; ++x) {
                const int ix = std::clamp(static_cast<int>((sx + x) * dx), 0, image.width - 1);
                const Color c = image.pixels[row + ix];
                if (c.a != 255) { return false; }
                pixels_[y * width + x] = 0xff000000U | (static_cast<unsigned>(c.r) << 16U) |
                                         (static_cast<unsigned>(c.g) << 8U) | c.b;
            }
        }
        POINT source{};
        SIZE size{width, height};
        if (!UpdateLayeredWindow(popup_, nullptr, &destination, &size, dc_, &source, 0, nullptr, ULW_OPAQUE)) {
            return false;
        }
        if (!shown_) {
            ShowWindow(popup_, SW_SHOWNOACTIVATE);
            shown_ = true;
        }
        return true;
    }

  private:
    void clear_bitmap() noexcept {
        if (old_) { SelectObject(dc_, old_); }
        if (bitmap_) { DeleteObject(bitmap_); }
        bitmap_ = nullptr;
        old_ = nullptr;
        pixels_ = nullptr;
    }
    bool prepare(int width, int height) {
        if (width == width_ && height == height_ && pixels_) { return true; }
        clear_bitmap();
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits{};
        bitmap_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap_ || !bits) { return false; }
        old_ = SelectObject(dc_, bitmap_);
        if (!old_) { return false; }
        width_ = width;
        height_ = height;
        pixels_ = static_cast<std::uint32_t*>(bits);
        return true;
    }

    HWND owner_{};
    HWND popup_{};
    HDC dc_{};
    HBITMAP bitmap_{};
    HGDIOBJ old_{};
    std::uint32_t* pixels_{};
    int width_{}, height_{};
    bool shown_{};
};
} // namespace paint::forms
#endif
