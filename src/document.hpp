#pragma once
#include "superimpose.hpp"
#include "atlas.hpp"
#include "curve.hpp"
#include "guide.hpp"
#include "raster.hpp"
#include "warp.hpp"
#include <deque>
#include <memory>
namespace paint {
enum class Tool {
    Select,
    Lasso,
    Pencil,
    Fill,
    Text,
    Eraser,
    Picker,
    Magnifier,
    Brush,
    Shape,
    Path,
    Stamp,
    Reshape,
    Guide,
    Freehand,
    Spirograph
};
struct SelectionSource {
    Image image;
    int x = 0, y = 0;
    bool feathered = false, transparent = false;
    Color secondary;
};
struct FloatingSelection {
    Image image;
    int x = 0, y = 0;
    bool active = false;
    std::vector<std::uint8_t> coverage;
    std::vector<Point> outline;
    std::shared_ptr<const SelectionSource> source;
    // Canvas selections become persistent masks while painting. Pasted pixels
    // remain floating and never restrict edits underneath them.
    bool canvas_selection = false, on_canvas = false;
    // A paste made with the Superimpose option: placed (moved and scaled)
    // like any paste, but committing it makes Document::superimposed of it
    // instead of merging it into the picture.
    bool superimpose = false;
    bool contains(int px, int py) const;
    std::vector<std::uint8_t> transformed_mask(const AffineMap& map, Rect bounds) const;
    void composite_onto(Image& target) const;
};
// Every run shares an immutable session background. Retained node edits replay
// the runs in order, preserving their styles and the artwork underneath.
struct PathRun {
    std::size_t start = 0, count = 0;
    Ink ink;
    Ink alternate;
    bool outline = true, fill = false, continuous = true;
    Brush fill_brush = Brush::Round;
    Ink body;
    bool alt_carries_body = false;
};
struct PathSegment {
    std::size_t first = 0, last = 0;
    CurveGeometry geometry;
};
struct PathEdge {
    std::size_t first = 0, last = 0;
};
struct EditablePath {
    std::vector<PathSegment> segments;
    std::vector<Point> nodes;
    std::vector<PathRun> runs;
    std::shared_ptr<const Image> base;
    std::size_t start = 0;
    std::uint64_t session = 0;
    bool extending = false;
    Ink ink;
    Ink alternate;
    bool outline = true, fill = false, continuous = false;
    Brush fill_brush = Brush::Round;
    Ink body;
    bool alt_carries_body = false;
};
struct EditableCurve {
    CurveGeometry geometry;
    std::shared_ptr<const Image> base;
    std::uint64_t session = 0;
    bool line_set = false, secondary = false;
    Ink ink;
};
// The pixels an undo step changed (owner, 2026-12-29: undo stores only
// changed tiles): the 64 x 64 tiles of a `width` x `height` image where it
// differs from the image of the step above it, with this step's pixels.
// Each rectangle's pixels lie in `pixels` row by row, in rectangle order.
struct ImageTiles {
    int width = 0;
    int height = 0;
    std::vector<Rect> rects;
    std::vector<Color> pixels;
    bool active() const { return width != 0; }
    std::size_t bytes() const;
};
// One undo or redo step. Its picture is whole in `image`, or, when
// `tiles.active()`, the tiles where it differs from the picture of the step
// above it in its history. The top step of each history is whole: a push
// compacts the step it covers, a pop makes the step below whole again
// (document.cpp, push_step and pop_step).
struct Snapshot {
    Image image;
    AtlasState atlas;
    std::uint64_t revision = 0;
    EditablePath path;
    EditableCurve curve;
    FloatingSelection selection;
    ImageTiles tiles;
    std::size_t bytes() const;
};
struct Document {
    Image image;
    std::shared_ptr<const SvgSource> svg_source;
    AtlasState atlas;
    std::uint64_t atlas_epoch = 0;
    FloatingSelection selection;
    // The superimposed image (superimpose.hpp): view state, not part of the
    // picture. It is in no undo snapshot, is not saved or exported, and stays
    // across picture edits until it is removed.
    SuperimposedImage superimposed;
    Image stamp;
    Ink ink, alt_ink;
    Ink primary_ink() const;
    Ink alternate_ink() const;
    Ink body_ink() const;
    bool alt_carries_body = false;
    Tool tool = Tool::Pencil;
    Shape shape = Shape::Rectangle;
    StampShape stamp_shape = StampShape::Circle;
    bool stamp_transparent = true;
    bool transparent_selection = false;
    bool shape_outline = true, shape_fill = false;
    Brush shape_fill_brush = Brush::Round;
    bool continuous_path = true;
    EditablePath path;
    std::uint64_t next_path_session = 1;
    EditableCurve curve;
    std::uint64_t next_curve_session = 1;
    std::string filename;
    std::uint64_t revision = 0, saved_revision = 0, next_revision = 1;
    std::deque<Snapshot> undo_history, redo_history;
    std::size_t history_bytes = 0;
    Document();
    bool dirty() const;
    void replace_container(ImageContainer replacement, const std::string& path);
    void configure_atlas(const AtlasGrid& grid);
    void leave_atlas();
    void sync_atlas();
    void atlas_select(int index, bool control = false);
    void atlas_step(int direction);
    void make_icon_sizes(const std::vector<int>& sizes, bool cursor,
                         IconSizePolicy policy = IconSizePolicy::AddMissing);
    void generate_icon_targets(const std::vector<IconGenerationTarget>& targets,
                               const std::vector<int>& removals, bool cursor);
    void set_hotspot(int x, int y);
    Image output_image() const;
    ImageContainer output_container(bool cursor) const;
    void assign_canvas(Image replacement);
    bool fixed_canvas() const;
    bool has_legacy_xor() const;
    void require_rgba_transform() const;
    void checkpoint();
    // Takes back the last checkpoint without restoring it: the document's
    // image stays, and the step below is made whole.
    void drop_checkpoint();
    void undo();
    void redo();
    void replace(Image replacement, const std::string& path);
    void new_image(int width = 960, int height = 640);
    // A paste: a floating selection at (x, y). With `superimpose` it records
    // no undo step and never enlarges the canvas, since committing it only
    // sets `superimposed` (it replaces any earlier superimposed image).
    void paste(const Image& pasted, int x = 0, int y = 0, bool superimpose = false);
    void select(Rect bounds, const std::vector<Point>& lasso = {});
    void select_mask(const SelectionMask& mask);
    void edit_selection(const std::vector<Point>& polygon, bool subtract);
    void commit_selection();
    void settle_selection();
    void lift_selection();
    Image selected_image() const;
    void constrain_selection(Image& target, const Image& base) const;
    void delete_selection();
    void select_all();
    void invert_selection();
    void crop();
    void resize(int width, int height, bool scale);
    void rotate(int turns);
    void flip(bool horizontal);
    void invert_colors();
    void commit_path();
    void add_path_node(Point point);
    void end_path_geometry();
    void move_path_node(std::size_t index, Point point);
    std::vector<PathEdge> path_edges() const;
    int swap_path_segment(PathEdge edge, CurveKind kind);
    // The polygon editor's knob edits (the Path tool). A run keeps at least
    // path_run_minimum nodes: three when closed, two when open.
    // The straight edge of path_edges() nearest `point` within `reach`
    // picture pixels; none (first == last) when there is none. Curved edges
    // keep their own handles and are not split.
    PathEdge nearest_straight_path_edge(Point point, double reach) const;
    // Inserts a node at `point` on the straight edge `edge`, one undo step;
    // returns its index, or -1 (nothing changes) when `edge` is not a
    // straight edge of the path.
    int split_path_edge(PathEdge edge, Point point);
    // Removes node `index` with every node at the same place (a junction of
    // snapped runs), one undo step. False, changing nothing, when a run would
    // fall below its minimum.
    bool remove_path_node(std::size_t index);
    std::vector<Point> path_contour(std::size_t start, std::size_t count, bool closed,
                                    double tolerance = 0.125) const;
    void sync_path();
    void restore_path(const EditablePath& previous);
    Image path_image(const Point* next = nullptr) const;
    void begin_curve(CurveKind kind, Point start, bool secondary = false);
    bool establish_curve(Point end);
    void sync_curve();
    void commit_curve();
    void restore_curve(const EditableCurve& previous);
    Image curve_image(const Point* pending_end = nullptr) const;
    Image visible_image() const;
};
} // namespace paint
