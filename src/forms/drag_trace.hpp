#pragma once

#if defined(PLAN_PAINT_DRAG_TRACE)
#include <cstddef>
#include <string>

namespace paint::forms {
class Editor;
class PaintCanvas;
namespace drag_trace {
// UI-thread only. Each parent precedes its children. The fixed buffer is
// drained after the last frame so serialization cannot enter the profile.
class Scope final {
  public:
    explicit Scope(const char* name);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
  private:
    int index_{-1};
};
void sample_latest(PaintCanvas& canvas, double& x, double& y);
void frame_target(long long target_ns, long long period_ns, bool paced);
bool immediate();
void pixels(std::size_t checked, std::size_t written);
std::string run(Editor& editor, int moves);
void cancel(Editor& editor);
}
}
#define PAINT_SCOPE(id, name) paint::forms::drag_trace::Scope id(name)
#else
#define PAINT_SCOPE(id, name) static_cast<void>(0)
#endif
