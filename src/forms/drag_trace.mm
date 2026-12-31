// Only linked into PLAN_PAINT_DRAG_TRACE builds. Events stay inside this
// process. The main queue drives GUI.Forms window dispatch without
// waiting for an MCP round trip or forcing a display after every move.
#import <AppKit/AppKit.h>
#include "forms/drag_trace.hpp"
#include "forms/editor.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>

@protocol PlanPaintMetrics
- (std::string)hostJSON;
@end

namespace paint::forms::drag_trace {
namespace {
using Clock = std::chrono::steady_clock;
struct Record final {
    const char* name{};
    int parent{};
    int step{};
    long long begin{};
    long long end{};
    long long cpu{};
    long long target_ns{};
    long long period_ns{};
    int sampled{};
};
struct Trace final {
    std::array<Record, 65536> records{};
    int size{};
    int parent{-1};
    bool overflow{};
    bool active{};
    bool held{};
    bool immediate{};
    int rate{120};
    bool realtime{};
    bool latch{};
    bool stagger{};
    bool load{};
    std::size_t flexible{};
    std::array<bool, 3> owed{};
    std::array<int, 3> ticks{};
    int step{};
    int limit{};
    std::size_t checked{};
    std::size_t written{};
    std::clock_t start_cpu{};
    long long start{};
    long long last{};
};
Trace trace{};
dispatch_source_t driver{};
__weak NSWindow* target{};
std::weak_ptr<Editor> owner{};

long long now() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
}
long long cpu() {
    timespec time{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time);
    return time.tv_sec * 1000000000LL + time.tv_nsec;
}
// Independent display clients, registered before the editor. Each has
// two 1.5 ms jobs and one 6 ms job per three ticks. The flexible
// variants can move the additional work within those same three ticks.
// CPU time keeps OS preemption out of the demand.
std::array<gui_forms::AnimationTimer, 3> clients{};
struct Client final {
    std::size_t index;
    gui_forms::AnimationTickResult operator()(gui_forms::FrameTime presentation) const {
        const int slot = trace.ticks[index]++;
        const int heavy = trace.stagger ? static_cast<int>(index) : 0;
        bool expensive = slot % 3 == heavy;
        if (index >= clients.size() - trace.flexible) {
            // All extra jobs arrive together. Look at the clock again
            // between clients. Leave 4 ms for the foreground and reserve
            // each remaining client's base job. The third tick must pay
            // any debt, even if the estimate was wrong.
            if (slot % 3 == 0) { trace.owed[index] = true; }
            const std::chrono::microseconds required(10000 + 1500 * (2 - static_cast<int>(index)));
            expensive = trace.owed[index] &&
                (slot % 3 == 2 || presentation - Clock::now() >= required);
            if (expensive) { trace.owed[index] = false; }
        }
        Scope work(expensive ? "heavy client" : "light client");
        frame_target(std::chrono::duration_cast<std::chrono::nanoseconds>(
            presentation.time_since_epoch()).count(), 0, true);
        const long long until = cpu() + (expensive ? 6000000LL : 1500000LL);
        while (cpu() < until) {}
        return gui_forms::AnimationTickResult::unchanged;
    }
};
void stop() {
    for (gui_forms::AnimationTimer& client : clients) { client.stop(); }
    trace.active = false;
    if (driver) {
        dispatch_source_cancel(driver);
        driver = nil;
    }
    owner.reset();
    target = nil;
}
void save(const char* name, const std::string& json) {
    std::FILE* file = std::fopen(name, "w");
    if (file) {
        std::fputs(json.c_str(), file);
        std::fclose(file);
    }
}
void snapshot(NSView* view, const char* name, const char* metrics) {
    if ([view respondsToSelector:@selector(hostJSON)]) save(name, [(id<PlanPaintMetrics>)view hostJSON]);
    const std::shared_ptr<Editor> editor = owner.lock();
    if (editor && (*editor).canvas().attached_window()) {
        save(metrics, (*(*editor).canvas().attached_window()).metrics_snapshot().to_json());
    }
}
void finish(NSWindow* window, const char* status) {
    const long long duration = now() - trace.start;
    const double seconds = static_cast<double>(std::clock() - trace.start_cpu) / CLOCKS_PER_SEC;
    trace.active = false;
    snapshot(window.contentView, "after.json", "end.json");
    stop();
    std::FILE* file = std::fopen("trace.csv", "w");
    if (!file) return;
    std::fputs("name,parent,step,begin_ns,end_ns,cpu_ns,target_ns,period_ns,sampled\n", file);
    for (int i = 0; i < trace.size; ++i) {
        const Record& r = trace.records[static_cast<std::size_t>(i)];
        std::fprintf(file, "%s,%d,%d,%lld,%lld,%lld,%lld,%lld,%d\n", r.name, r.parent, r.step, r.begin - trace.start,
                     r.end - trace.start, r.cpu, r.target_ns, r.period_ns, r.sampled);
    }
    std::fclose(file);
    // An offscreen readback after timing, never inside a measured draw.
    NSView* view = window.contentView;
    if (view != nil) {
        NSBitmapImageRep* image = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
        if (image) {
            [view cacheDisplayInRect:view.bounds toBitmapImageRep:image];
            [[image representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@"frame.png" atomically:YES];
        }
    }
    file = std::fopen("done.tmp", "w");
    if (file) {
        std::fprintf(file, "%s steps=%d duration_ns=%lld cpu_s=%.6f checked=%zu written=%zu overflow=%d\n",
                     status, trace.step, duration, seconds, trace.checked, trace.written, static_cast<int>(trace.overflow));
        std::fclose(file);
        std::rename("done.tmp", "done.txt");
    }
}
// The same document trajectory at either sampling boundary.
gui_forms::Point trajectory(PaintCanvas& canvas, int step) {
    const gui_forms::Point origin = canvas.bitmap_point_to_client({0, 0});
    const double phase = static_cast<double>(step) / trace.rate;
    return {origin.x + 880 * (0.65 + 0.29 * std::sin(phase * 12.0)),
            origin.y + 510 * (0.66 + 0.28 * std::cos(phase * 17.0))};
}
void tick(void*) {
    NSWindow* window = target;
    const std::shared_ptr<Editor> editor = owner.lock();
    if (!editor || !(*editor).canvas().attached_window() || !window || window != NSApp.keyWindow || !window.isVisible) {
        finish(window, "interrupted");
        return;
    }
    if (trace.step == trace.limit) {
        if (now() - trace.last >= (trace.realtime ? 120000000LL : 50000000LL)) {
            const bool pending = trace.held ? (*editor).canvas().has_pointer_capture() : (*editor).placing_shape();
            finish(window, pending ? "paused" : "lost");
        }
        return;
    }
    PaintCanvas& canvas = (*editor).canvas();
    namespace gf = gui_forms;
    gf::Window& host = *canvas.attached_window();
    const gui_forms::Rect area = canvas.absolute_bounds();
    const gui_forms::Point origin = canvas.bitmap_point_to_client({0, 0});
    const gui_forms::Point extent = canvas.bitmap_point_to_client({959, 639});
    constexpr double width = 880, height = 510;
    if (origin.x < 0 || origin.y < 0 || origin.x + width > std::min(area.width, extent.x) ||
        origin.y + height > std::min(area.height, extent.y)) {
        finish(window, "outside-canvas");
        return;
    }
    if (!trace.active) {
        const gf::Point start = gf::Point(area.x + origin.x + 60, area.y + origin.y + 60);
        static_cast<void>(host.dispatch_pointer({gf::PointerAction::down, gf::PointerButton::primary, start}));
        if (!trace.held) {
            static_cast<void>(host.dispatch_pointer({gf::PointerAction::up, gf::PointerButton::primary, start}));
        }
        if (trace.held ? !canvas.has_pointer_capture() : !(*editor).placing_shape()) {
            finish(window, "no-placement");
            return;
        }
        snapshot(window.contentView, "before.json", "begin.json");
        trace.start = now();
        trace.start_cpu = std::clock();
        trace.active = true;
        if (trace.load) {
            for (std::size_t i = 0; i < clients.size(); ++i) {
                clients[i].start_every_frame(*editor, Client{i});
            }
        }
        return;
    }
    // Real-time mode consumes the latest point on a fixed time axis.
    // A blocked UI thread cannot lengthen the gesture by replaying steps.
    if (trace.realtime) {
        const long long due = (now() - trace.start) * trace.rate / 1000000000LL;
        if (due <= trace.step) { return; }
        trace.step = static_cast<int>(std::min<long long>(due, trace.limit));
    } else {
        ++trace.step;
    }
    const gf::Point client = trajectory(canvas, trace.step);
    const gf::Point point{area.x + client.x, area.y + client.y};
    Scope event("dispatch pointer");
    static_cast<void>(host.dispatch_pointer({gf::PointerAction::move,
        trace.held ? gf::PointerButton::primary : gf::PointerButton::none, point}));
    trace.last = now();
}
} // namespace

Scope::Scope(const char* name) {
    if (!trace.active) return;
    if (trace.size >= static_cast<int>(trace.records.size())) {
        trace.overflow = true;
        return;
    }
    index_ = trace.size++;
    trace.records[static_cast<std::size_t>(index_)] = {name, trace.parent, trace.step, now(), 0, cpu()};
    trace.parent = index_;
}
Scope::~Scope() {
    if (index_ < 0) return;
    Record& record = trace.records[static_cast<std::size_t>(index_)];
    record.cpu = cpu() - record.cpu;
    record.end = now();
    trace.parent = record.parent;
}
// Diagnostic only. Emulate an independently readable input sample by
// taking the last elapsed point from the deterministic test trajectory.
// Never query the system cursor, synthesize a button event or extrapolate.
void sample_latest(PaintCanvas& canvas, double& x, double& y) {
    if (!trace.active || trace.parent < 0 || trace.overflow) { return; }
    int step = trace.step;
    if (trace.latch) {
        const long long due = (now() - trace.start) * trace.rate / 1000000000LL;
        step = static_cast<int>(std::min<long long>(due, trace.limit));
        const gui_drawing::PointF point = canvas.client_to_bitmap(trajectory(canvas, step));
        x = point.x;
        y = point.y;
    }
    trace.records[static_cast<std::size_t>(trace.parent)].sampled = step;
}
void frame_target(long long target_ns, long long period_ns, bool paced) {
    if (!trace.active || trace.parent < 0 || trace.overflow) { return; }
    Record& row = trace.records[static_cast<std::size_t>(trace.parent)];
    row.target_ns = paced ? target_ns - trace.start : 0;
    row.period_ns = period_ns;
}
bool immediate() { return trace.active && trace.immediate; }
void pixels(std::size_t checked, std::size_t written) {
    if (trace.active) {
        trace.checked += checked;
        trace.written += written;
    }
}
void cancel(Editor& editor) {
    if (owner.lock().get() == &editor) stop();
}
std::string run(Editor& editor, int moves) {
    if (!std::getenv("PLAN_PAINT_DISPOSABLE_TRACE") || trace.limit != 0 || moves < 1 || moves > 1200 ||
        !NSThread.isMainThread || driver || editor.document.dirty() || editor.placing_shape() ||
        editor.document.selection.active || !editor.document.filename.empty() || !NSApp.keyWindow || NSApp.keyWindow != NSApp.mainWindow ||
        editor.document.image.width != 960 || editor.document.image.height != 640 ||
        editor.settings.drag_shapes) return "Requires an isolated, clean click-to-place session and 1..1200 moves";
    trace.immediate = std::getenv("PLAN_PAINT_TRACE_IMMEDIATE") != nullptr;
    trace.realtime = std::getenv("PLAN_PAINT_REALTIME") != nullptr;
    trace.held = std::getenv("PLAN_PAINT_TRACE_HELD") != nullptr;
    trace.latch = trace.realtime && trace.held && std::getenv("PLAN_PAINT_LATCH");
    trace.stagger = std::getenv("PLAN_PAINT_STAGGER") != nullptr;
    trace.flexible = std::getenv("PLAN_PAINT_TWO_FLEX") ? 2U :
                     std::getenv("PLAN_PAINT_ONE_FLEX") ? 1U : 0U;
    trace.load = trace.flexible != 0 || trace.stagger || std::getenv("PLAN_PAINT_ALIGNED");
    trace.rate = std::getenv("PLAN_PAINT_TRACE_FAST") ? 480 : 120;
    const long long period = 1000000000LL / trace.rate;
    editor.settings.drag_shapes = trace.held;
    editor.choose_shape(Shape::Rectangle);
    trace.start = now();
    trace.start_cpu = std::clock();
    trace.size = 0;
    trace.step = 0;
    trace.parent = -1;
    trace.checked = trace.written = 0;
    trace.overflow = false;
    trace.limit = moves;
    target = NSApp.keyWindow;
    owner = std::static_pointer_cast<Editor>(editor.shared_from_this());
    driver = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    if (!driver) return "No timer";
    dispatch_source_set_event_handler_f(driver, tick);
    dispatch_source_set_timer(driver, dispatch_time(DISPATCH_TIME_NOW, 300000000LL), period, 100000U);
    dispatch_resume(driver);
    return "started";
}
} // namespace paint::forms::drag_trace
