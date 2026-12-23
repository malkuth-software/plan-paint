#pragma once
#include "carpet.hpp"
#include "recovery.hpp"
#include "file_change.hpp"
#include "file_reveal.hpp"
#include <future>
#include <span>
#include <thread>
#include <gui_forms/timer.hpp>
#include <gui_forms/animation/frame_publication/frame_publication.hpp>
#include <gui_forms/controls/settings.hpp>
#include "forms/interface_theme.hpp"
#include "forms/pattern_canvas.hpp"
#include "color_tools.hpp"
#include "desktop.hpp"
#include "document.hpp"
#include "forms/dialog.hpp"
#include "dither.hpp"
#include "forms/help.hpp"
#include "forms/ribbon.hpp"
#include "material.hpp"
#include "paint_tools.hpp"
#include "spirograph.hpp"
#include "text_session.hpp"
#include "warp_session.hpp"
#include "canvas_surface.hpp"
#include <gui_forms/application.hpp>
#include <gui_forms/basic_controls.hpp>
#include <gui_forms/canvas.hpp>
#include <gui_forms/live_surface.hpp>
#include <gui_forms/controls/combo_box.hpp>
#include <gui_forms/controls/content_text_editor.hpp>
#include <gui_forms/controls/track_bar.hpp>
#include <gui_forms/delegate.hpp>
#include <gui_forms/host.hpp>
#include <gui_forms/components/print_dialog/print_dialog.hpp>
namespace paint::forms {
class Editor;
struct BackingRenderJob;
struct CanvasWorkStatistics {
    // view_preparations: whole CONV surfaces built for the rotated view (a
    // new or resized picture); an edit recompiles only its own cells.
    std::uint64_t view_preparations = 0, view_renders = 0, stamp_preparations = 0, stamp_renders = 0;
    // Rotated-view frame pixels whose CONV sample was evaluated (whole
    // frames, pan bands and the view over an edit).
    std::uint64_t view_resampled_pixels = 0;
    // Viewport conversions run, and the output pixels they wrote (a brush stroke converts its own few).
    std::uint64_t viewport_conversions = 0, viewport_converted_pixels = 0;
    // Rotated-view frames made by moving the kept pixels of the last frame
    // by a pan of whole units and rendering only the exposed bands, and the
    // pixels those bands rendered.
    std::uint64_t view_shifts = 0, view_shift_pixels = 0;
};
class PaintCanvas final : public gui_forms::RasterCanvas {
  public:
    PaintCanvas(gui_forms::StableId id, std::weak_ptr<Editor> editor);
    ~PaintCanvas() override;
    void publish_pixels(const Image& source, Rect damage);
    std::shared_ptr<gui_forms::LiveSurface> display_surface() const { return display_surface_; }
    void set_transparency_colors(gui_forms::Color first, gui_forms::Color second);
    void publish_source(const Image& source, Rect damage);
    // What the canvas shows for `source` (the picture as refresh composes
    // it): `source` itself, or, while an image is superimposed (or a
    // superimposed paste is being placed), `source` with that image blended
    // over it, in superimposed_view_, which this canvas owns and reuses.
    // Only `damage` is recomposed when it names a part of a picture of the
    // same size; an empty damage recomposes everything. The result is valid
    // until the next call.
    const Image& superimposed_source(const Image& source, Rect damage);
    void prepare_display();
    void display_frame(gui_forms::FrameTime now);
    const CanvasWorkStatistics& work_statistics() const noexcept {
        return work_statistics_;
    }
    void set_zoom(double zoom);
    void set_view_origin(gui_drawing::PointF origin);
    void set_view(double zoom, gui_drawing::PointF origin);
    void arrange(gui_forms::Rect bounds) override;
    bool view_busy() const;
    std::string view_error;
    // The surround's tile for the editor's canvas_backing setting: starts
    // its render on a worker unless it is loaded or rendering. Call it when
    // the setting changes; attaching and arranging the canvas call it too.
    // The image is loaded or replaced only when the worker delivers
    // (deliver_backing), never during paint; until then the surround is the
    // material's plain colour.
    void request_backing();
    // The worker's delivery, on the UI thread: loads the tile when it is
    // still the chosen material, else asks for the chosen one. A failed
    // render leaves the plain colour.
    void deliver_backing();
    // Whether the chosen material's tile is loaded.
    [[nodiscard]] bool backing_ready() const noexcept;
    // The rotated view's last rendered frame: BGRA, premultiplied, rows of
    // rendered width times four bytes (empty before the first render). For
    // checks that a shifted frame equals a whole render.
    [[nodiscard]] std::span<const std::byte> rendered_view_pixels() const& noexcept { return rotated_pixels_; }
    std::span<const std::byte> rendered_view_pixels() const&& = delete;

    double view_angle = 0;
    gui_drawing::PointF document_point(gui_drawing::PointF point) const noexcept;
    gui_forms::Rect view_bounds() const noexcept;
    Point visible_paste_origin(int width, int height);
    gui_forms::Point rotation_handle() const noexcept;
    void stroke_outline(gui_forms::Painter& painter, gui_drawing::RectI pixels, gui_forms::Color color,
                        double width) const;

    gui_forms::Rect bitmap_to_client(gui_drawing::RectI pixels) const noexcept;
    gui_drawing::PointF client_to_bitmap(gui_forms::Point client) const noexcept;
    // The exact inverse of client_to_bitmap: a document point in client
    // coordinates, from the bitmap origin as RasterCanvas places it (snapped
    // to its device fraction in a binary view), so overlays and synthetic
    // pointers land where input maps back.
    gui_forms::Point bitmap_point_to_client(gui_drawing::PointF point) const noexcept;
    gui_drawing::PointF view_point(gui_drawing::PointF point) const noexcept;
    void on_paint(gui_forms::Painter& painter, gui_forms::Rect damage) override;

  protected:
    // The mouse raisers hand the target phase to handle_pointer; leave comes
    // from the hover tracking and carries the last window position seen.
    void on_mouse_down(gui_forms::MouseEventArgs& arguments) override;
    void on_mouse_up(gui_forms::MouseEventArgs& arguments) override;
    void on_mouse_move(gui_forms::MouseEventArgs& arguments) override;
    void on_mouse_wheel(gui_forms::MouseEventArgs& arguments) override;
    void on_mouse_leave() override;
    void on_attached_to_window() override;
    void on_detaching_from_window(gui_forms::SurfaceRoot& former_window) noexcept override;
    void on_dispose() noexcept override;

  public:
    void on_paint_overlay(gui_forms::Painter& painter, gui_forms::Rect damage) override;
    gui_forms::SemanticDescriptor semantic_descriptor() const override;

  private:
    // The editor's pointer handling, in the routed form, for one event at
    // the target: down, up, move and wheel end their route here.
    void handle_pointer(gui_forms::PointerEvent& event);
    // The window position of the last mouse event, for the leave event.
    gui_forms::Point last_window_position_{};
    friend class Editor;
    std::shared_ptr<gui_forms::LiveSurface> display_surface_, viewport_surface_, viewport_source_;
    std::uint64_t viewport_generation_ = 0;
    gui_forms::Rect viewport_bounds_;
    gui_drawing::PointF viewport_origin_;
    double viewport_zoom_ = 0, viewport_scale_ = 0;
    // The sheet's client origin at the last conversion: a pan by whole
    // device pixels moves the kept pixels and converts the exposed band.
    gui_forms::Point viewport_sheet_;
    // The viewport conversion's per-column tables (source byte offset and
    // checker column), reused from frame to frame.
    std::vector<std::size_t> viewport_columns_;
    std::vector<int> viewport_cells_;
    std::size_t translucent_pixels_ = 0;
    // Source pixels published since the viewport conversion last ran (empty:
    // none). A view change converts everything regardless.
    Rect viewport_dirty_;
    gui_forms::Color transparency_first_ = gui_forms::Color::rgba(246, 247, 249);
    gui_forms::Color transparency_second_ = gui_forms::Color::rgba(211, 215, 220);
    void paint_display(gui_forms::Painter& painter);
    Image superimposed_view_;
    CanvasWorkStatistics work_statistics_;
    gui_forms::FrameRequestToken display_request_;
    gui_forms::FrameTime next_display_{};
    // The pending display request is the rest render after a pan by a
    // fraction of a unit; a change of view replaces it with a frame.
    bool settling_display_ = false;
    // Renders the rotated frame for the current view; exact refuses a frame
    // left a fraction of a unit from the view (the rest render). Returns
    // whether what the canvas shows changed.
    [[nodiscard]] bool render_display(bool exact);
    // Whether the rendered frame is of this picture at the view's angle and
    // zoom; a pan since is drawn as a move of the frame (paint_rotated).
    [[nodiscard]] bool frame_shows_view() const noexcept;
    // Renders the frame when the view turned or zoomed after the display
    // deadline last ran, so that every painted frame shows one view: its
    // picture, outline, overlay and handle. Runs in arrange, which a change
    // of view asks for (prepare_display); the paint after it only reads.
    void render_for_frame();
    // Asks for the display deadline's render.
    void schedule_display();
    // Evaluates the CONV samples (view_samples_) of the frame area {left,
    // top, columns, rows} (inside rendered_size_) at the current angle and
    // zoom and the frame's origin (rendered_origin_).
    void sample_rotated_area(int left, int top, int columns, int rows);
    // Composites the area's samples over the transparency background (and
    // the atlas context) into rotated_pixels_.
    void composite_rotated_area(const Editor& editor, int left, int top, int columns, int rows);
    // Moves rotated_pixels_ and view_samples_ by (shift_x, shift_y) whole
    // units, each smaller than the frame's side, and renders the bands the
    // move exposed; the caller has moved rendered_origin_ by as much.
    void shift_rotated_frame(const Editor& editor, int shift_x, int shift_y);
    // Builds view_surface_ through view_source_ (a new or resized picture).
    void build_view_surface();
    // The bitmap's origin in client units as RasterCanvas places it (its
    // content offset): a pan's scroll copy moves the painted canvas by the
    // change of this point.
    [[nodiscard]] gui_forms::Point view_anchor() const noexcept;
    // A pan or zoom: sets the view, then damages the rotation handle where
    // it is now and where a scroll copy moved its old pixels, since the
    // handle keeps to the viewport's edge while the content moves.
    void apply_view(double zoom, gui_drawing::PointF origin);
    std::weak_ptr<Editor> editor_;
    gui_forms::ImageId backing_, repeated_, reference_;
    // The turned view's last rendered frame. A live surface, whose next frame
    // needs no change of the window's image resources.
    std::shared_ptr<gui_forms::LiveSurface> rotated_;
    Image view_source_;
    // The CONV surface through view_source_: built whole for a new picture,
    // the rows holding an edit recompiled (publish_source).
    CanvasSurface view_surface_;
    // Counts whole builds of view_surface_; a frame rendered from another
    // build is rendered whole.
    std::uint64_t surface_build_ = 1, rendered_build_ = 0, rendered_revision_ = 0;
    // Source pixels edited since the last frame (empty: none): the frame is
    // resampled over them and four pixels around (the surface's reach).
    Rect view_damage_;
    // The frame's CONV samples (straight alpha, one per frame pixel), kept
    // apart from the composited rotated_pixels_ so that a change of the
    // canvas's other content composites again without resampling.
    std::vector<Color> view_samples_;
    double rendered_angle_ = 0, rendered_zoom_ = 0;
    gui_drawing::PointF rendered_origin_;
    gui_forms::Size rendered_size_;
    // The rotated frame's pixels (owned here, reused frame to frame; its
    // length is rendered width * height * 4) and view_anchor() when they
    // were rendered, less the frame's residual offset from the view:
    // paint_rotated draws the frame moved by the anchor's change since,
    // which is what a scroll copy did to the painted canvas.
    std::vector<std::byte> rotated_pixels_;
    gui_forms::Point rendered_anchor_;
    // The surround's tile origin in client units: it follows pans only, so
    // turning or zooming the view leaves the surround still; and the view
    // angle it was last placed for.
    gui_forms::Point backing_anchor_;
    double backing_angle_ = 0;
    void paint_rotated(gui_forms::Painter& painter);

    CanvasBacking loaded_backing_ = CanvasBacking::Count;
    // The material the editor's settings choose (the pale felt detached).
    [[nodiscard]] CanvasBacking chosen_backing() const noexcept;
    // Cancels and joins the tile render, if any; its delivery then finds no job.
    void stop_backing() noexcept;
    std::shared_ptr<BackingRenderJob> backing_job_;
    std::thread backing_worker_;
    std::uint64_t atlas_revision_ = 0;
    void paint_atlas_context(gui_forms::Painter& painter, const Editor& editor);
};
// Publishes `pixels` (BGRA, premultiplied, rows of width * 4 bytes) as the
// newest frame of `surface`, made here when it is missing, of another size
// or wholly in use. False when no surface could be made.
[[nodiscard]] bool publish_view_image(std::shared_ptr<gui_forms::LiveSurface>& surface, int width, int height,
                                      std::span<const std::byte> pixels);
// The canvas pan, in screen pixels, of one wheel line (a detented notch):
// the Scroll distance setting, as in the original (a modest 6 by default).
double wheel_line_pixels(const EditorSettings& settings);
class Editor final : public gui_forms::Control {
  public:
    explicit Editor(gui_forms::StableId id);
    ~Editor() override;
    static constexpr bool initialize_tree_after_construction = true;
    void initialize_control_tree();
    void poll_warp();
    void poll_transform_preview();
    void prepare_stamp_view();
    // Returns whether the preview shown changed.
    [[nodiscard]] bool render_stamp_view();
    // Whether the stamp preview shown is of the current view. False only
    // for one a render can bring up to date: new stamp pixels start a worker
    // at the display deadline.
    [[nodiscard]] bool stamp_shows_view();
    void start_reshape();
    void request_rotation(double degrees);
    void request_skew(int width, int height, bool scale, double horizontal, double vertical);
    void finish_warp(bool place);
    void cancel_warp();
    bool warp_active() const;
    bool background_busy() const;
    void reset_stamp();
    void add_stamp_material();
    void update_stamp_hardness();
    double stamp_hardness = 1;
    CarpetParameters carpet_parameters;
    Image carpet_tile;
    BrushFamily brush_family = BrushFamily::Additive;
    DitherBrushMode dither_brush_mode = DitherBrushMode::Neighborhood;
    DitherOptions dither_options;
    bool gradient_fill = false;
    Gradient fill_gradient = gradient_presets().front().gradient;
    std::size_t gradient_stop = 0;
    std::vector<std::uint8_t> canvas_selection_mask() const;
    MixEffect mix_effect = MixEffect::Ripple;
    EraserMode eraser_mode = EraserMode::Hard;
    double effect_strength = 0.75, effect_scale = 24, effect_phase = 0;
    double heal_hardness = 0.35, heal_correction = 1;
    HealingOptions heal_options;
    bool set_heal_source = true, stabilize = false, glitter = false;
    double stabilizer_lag = 5;
    void regenerate_stamp();
    int stamp_width = 80, stamp_height = 80;
    double stamp_scale = 1, stamp_angle = 0, rotation_angle = 0, mesh_spacing = 60;
    void select_frame(int index, bool sequence = false);
    void set_reference_frame(int index);
    bool atlas_wrap = false, atlas_preserve_alpha = false;
    bool icon_index_paint = false;
    unsigned icon_primary_index = 0, icon_alt_index = 1;
    void choose_icon_index(unsigned entry, bool secondary);
    bool icon_palette_available();
    Image atlas_reference;
    int reference_frame = -1;
    std::uint64_t canvas_revision = 1;
    Guide guide;
    LassoMode lasso_mode = LassoMode::Free;
    double lasso_tolerance = 0.025;
    bool pick_hotspot = false, show_hotspot = false;
    Document document;
    std::shared_ptr<Image> custom_pattern = std::make_shared<Image>();
    std::uint64_t custom_pattern_revision = 1;
    bool pattern_editing = false;
    void toggle_pattern_canvas();
    void store_custom_pattern();
    void load_custom_pattern();
    CustomColors custom_colors;
    EditorSettings settings;
    InterfaceThemes interface_themes;
    int preview_interface_hue = -1;
    void start_recovery(const std::string& initial_path);
    void recovery_tick();
    void recover_document();
    void reset_recovery(bool discard, const std::string& opened_path = "");
    void settle_recovery();
    std::filesystem::path recovery_root;
    std::unique_ptr<RecoverySession> recovery_session;
    std::unique_ptr<gui_forms::Timer> recovery_timer;
    gui_forms::SubscriptionToken recovery_subscription;
    std::future<void> recovery_job;
    RecoveryRecord recovery_metadata;
    std::chrono::steady_clock::time_point recovery_deadline{};
    std::uint64_t recovery_capture_revision = 0;
    bool recovery_failed = false, recovery_startup_pending = false;
    // Served over MCP: the startup recovery offer is a native alert whose
    // modal loop would hold every MCP call, so it waits for an ordinary
    // launch (File > Recover still opens it).
    bool served_launch = false;
    // Fits the picture to the view on a served launch's first show, and
    // again while the window's layout settles (fit_tick).
    void first_show_fit();
    std::string recovery_notice;
    // A command-line file that failed to open. Ready may run before the host
    // can show modal UI, so the message waits for the first recovery tick.
    std::string startup_open_error;

    RecentFiles recent;
    // GUI.Forms' settings store (forms/stored_settings.hpp): the editor
    // settings and recent files beside the older files; invalid when it
    // could not open.
    gui_forms::Settings stored;
    int jpeg_quality = 92;
    // Superimpose (superimpose.hpp, Document::superimposed): the paste
    // option, and how the superimposed image is drawn. Both last for the
    // session; neither is saved.
    bool superimpose_paste = false;
    SuperimposeLook superimpose_look;
    // Removes the superimposed image, and a superimposed paste still being
    // placed; the Superimpose tab goes with them. Reached by Escape from a
    // context with nothing selected and by the tab's Remove; pointer presses
    // never remove it (owner, 2026-11-15).
    void remove_superimposed();
    // Whether Escape now has nothing else to end (no selection, text,
    // stamp, warp, path or curve in progress), so it removes the
    // superimposed image.
    [[nodiscard]] bool escape_reaches_superimposed() const;
    // The canvas text tool and sticky notes. `text` keeps Plan Paint's side:
    // the box, the style, the layout and preview (laid out and rendered with
    // Plan Paint's own engine), and a mirror of the editor's text and
    // selection. The editing (keys, input methods, undo, the clipboard and
    // accessibility) is the content editor's, `canvas_text()`.
    TextSession text;
    // The content editor (stable id "canvas-text"), a child of the Editor
    // above the canvas, shown while `text.active`. It paints nothing of its
    // own and is transparent to hits: Plan Paint draws the text, caret and
    // selection, and keeps the box handles and pointer placement.
    [[nodiscard]] gui_forms::ContentTextEditor& canvas_text() const noexcept { return *canvas_text_; }
    // Escape cancels and Control or Command + Enter places, ahead of the
    // editor; false for every other key.
    bool text_key(gui_forms::KeyEvent& event);
    bool text_command(const std::string& command);
    void finish_text(bool place);
    void text_focus(bool focused);
    void text_frame();
    // Places the editor over the text box (canvas client coordinates, then
    // the Editor's arrange) and submits Plan Paint's layout of its text for
    // the current revision. Called from refresh while text is active and
    // from every view change.
    void sync_canvas_text();
    void selection_frame();
    // The repeating UI timers of the caret blink and the selection's marching ants.
    // The timer calls the named member of the Editor that owns its token; the token
    // is disconnected on detach and by the Editor's destruction, so the callback
    // never outlives its target.
    struct FrameTick final {
        Editor* editor;
        void (Editor::*tick)();
        void operator()(gui_forms::FrameTime) const { ((*editor).*tick)(); }
    };
    bool show_help = false, eraser_soft = false;
    // The help book's system: its pages, Show me and the help tools.
    [[nodiscard]] gui_forms::HelpBookSystem& help_system() { return *help_system_; }
    SampleMode picker_mode = SampleMode::Exact;
    bool picker_magnifier = false;
    bool show_rulers = false, show_grid = false, show_status = true, full_screen = false;
    void open_editor_dialog(EditorDialogKind kind, bool secondary = false);
    void close_editor_dialog();
    // Writes settings to the settings store and their older file. The
    // settings already apply: a failure leaves them in force for this run
    // and is reported (error), never dropped, and never undoes the change.
    void persist_settings();
    std::optional<IconEffectSettings> last_icon_effect;
    bool export_toolbar_strip(const Image& image, bool bmp, const std::string& source_path);
    bool export_png_image(const Image& image, const std::string& suggested_name);
    std::string choose_export_directory(const std::string& initial_directory);
    std::string choose_asset_directory(const std::string& initial_directory);
    void copy_alpha_image(const Image& source);
    Image read_alpha_mask();
    void copy_asset_path(const std::string& path);
    RevealHandler reveal_asset = &reveal_in_file_manager;
    void open_browser_asset(const AssetPreview& preview);
    void use_asset_stamp(Image image);
    void insert_sticky_note();
    StickyNoteSettings sticky_note_settings;
    bool stamp_placement_active() const { return stamp_placement_; }
    bool can_apply_stamp_placement() const;
    void apply_stamp_placement();
    void cancel_stamp_placement();
    std::string asset_directory, asset_bookmark_path;
    std::vector<std::string> batch_sources;
    std::vector<std::string> choose_batch_sources(bool multiple = true);
    std::string choose_palette_file();
    bool export_palette(const std::vector<Color>& colors);
    bool save_export_report(const std::string& report,
                            const std::string& suggested_name = "icon-export-report.json");
    bool export_icon_variant(const std::vector<std::uint8_t>& bytes, bool cursor,
                             const std::string& suggested_name, const std::string& source_path);
    void arrange(gui_forms::Rect bounds) override;
    void on_paint(gui_forms::Painter& painter, gui_forms::Rect damage) override;
    void paint_canvas_overlay(gui_forms::Painter& painter, gui_forms::Rect damage);
    void on_key_preview(gui_forms::KeyEvent& event) override;
    // Escape that nothing in the ribbon used returns the keyboard to the
    // canvas.
    void on_key_bubble(gui_forms::KeyEvent& event) override;
    void on_drag(gui_forms::DragEvent& event) override;
    void ready(gui_forms::Window& window, gui_forms::ApplicationWindowHandle handle,
               const std::string& initial_path = {});
    void closing(gui_forms::HostCloseRequest& request);
    void execute(const std::string& command);
    // The open dialog's own window, or null (no dialog, an overlay dialog, or
    // a modal dialog whose window opens on the editor's next turn).
    [[nodiscard]] gui_forms::Window* dialog_window() const;
    // Dialogs run modally (show_modal, a nested loop) in a running
    // application. The native exercises turn this off to drive a dialog's
    // own window from their own loop.
    bool modal_dialogs = true;
    // Notices from a dialog's own window and the editor's posted work (the
    // functors in editor.cpp); serial names the dialog they concern.
    // The dialog window's close box closed it: forget it as Cancel would.
    void dialog_window_closed(std::uint64_t serial);
    // The dialog's window is ready (its handle), or stale (destroyed).
    void dialog_window_ready(std::uint64_t serial, gui_forms::ApplicationWindowHandle handle);
    // Shows the open dialog's window modally (ApplicationWindows::show_modal)
    // unless it was closed or replaced since `serial` was issued.
    void run_modal_dialog(std::uint64_t serial);
    void choose_tool(Tool tool);
    void on_attached_to_window() override;
    void on_detaching_from_window(gui_forms::SurfaceRoot& former_window) noexcept override;
    void choose_shape(Shape shape);
    void begin_path_swap(CurveKind kind);
    void begin_guide_swap(CurveKind kind);
    void edit_guide();
    void unset_guide();
    void refresh();
    void open_file(const std::string& path);
    void open_container(ImageContainer image, const std::string& path);
    void open_generated_image(Image image);
    bool save(bool save_as);
    bool save_path(const std::string& path);
    void file_watch_tick();
    std::string pending_save_path, deferred_command, deferred_open_path;
    Image deferred_generated_image;
    void complete_deferred_save();
    PaintCanvas& canvas();
    Spirograph spiro;
    bool spiro_lift = false;
    bool edit_path_nodes = false;
    void start_spirograph();
    void resize_spirograph(double scale);
    void spiro_choice(const std::string& id);
    void spiro_tray_pointer(int width, const gui_forms::PointerEvent& event);
    void cancel_spiro_drag();
    void rotate_view(double radians);
    void pointer(const gui_forms::PointerEvent& event);
    void canvas_control_action(int action);
    // A shape follows the pointer until the next click places it (Shape
    // gesture "Click to place", the default).
    bool placing_shape() const noexcept { return placing_shape_; }
    // Ends whatever is in progress (text, a warp, a gesture) and commits
    // live paths and curves; `deselect` commits the selection too.
    void finish_controls(bool deselect = false);

  private:
    void reset_file_watch();
    void reload_file();
    void reload_clicked(gui_forms::ButtonBase& button);
    bool confirm_disk_action(const std::string& message);
    std::string watched_path_, file_notice_;
    FileStamp watched_stamp_, disk_stamp_;
    std::uint64_t file_watch_generation_ = 0, file_check_generation_ = 0;
    std::future<FileStamp> file_check_;
    std::unique_ptr<gui_forms::Timer> file_timer_;
    gui_forms::SubscriptionToken file_subscription_;
    // A served launch's fit on first show (MCP round 5): the window's final
    // layout can come after the first fit (it opened 741 tall, then settled
    // at 733 and cut the picture off), so the fit is redone while the canvas
    // keeps changing size and nobody has changed the view, for a few seconds.
    std::unique_ptr<gui_forms::Timer> fit_timer_;
    gui_forms::SubscriptionToken fit_subscription_;
    gui_forms::Rect fitted_bounds_{};
    double fitted_zoom_ = 0;
    int fit_checks_ = 0;
    void fit_tick();
    std::shared_ptr<gui_forms::PrintDialog> print_dialog_;
    std::shared_ptr<gui_forms::Label> file_notice_label_;
    std::shared_ptr<gui_forms::Button> file_reload_;
    void initialize_canvas_controls();
    void install_generated_image(Image image);
    void arrange_canvas_controls(gui_forms::Rect area);
    void canvas_control_pointer(gui_forms::PointerAction action, gui_forms::PointerButton button);
    void canvas_control_clicked(gui_forms::ButtonBase& button);
    std::shared_ptr<gui_forms::Panel> canvas_controls_;
    std::array<std::shared_ptr<gui_forms::NumericUpDown>, 3> canvas_positions_;
    std::vector<std::shared_ptr<gui_forms::Button>> canvas_actions_;
    std::shared_ptr<gui_forms::CheckBox> canvas_alt_, canvas_shift_, canvas_center_;
    Point canvas_position_;
    bool canvas_control_stroke_ = false, canvas_control_dispatch_ = false;
    gui_forms::PointerButton canvas_control_button_ = gui_forms::PointerButton::primary;
    std::shared_ptr<PatternCanvas> pattern_canvas_;
    std::string pattern_storage_path_;
    bool help_shortcut();
    // The system's docked book: its close box, a page sent to it, and a
    // move to the help window or back.
    void help_close_requested();
    void help_docked_shown();
    void help_presentation_changed();
    // Shows the welcome when the pane opens before any page was shown.
    void show_first_help_page();
    int hit_path_node(Point point) const;
    Point snap_path_point(Point point) const;
    bool path_preview_point(Point& point) const;
    void publish_path_preview();
    gui_forms::AcceleratorToken help_accelerator_;
    WarpWorker warp_worker_, transform_preview_worker_;
    std::shared_ptr<const ConvWarpField> transform_preview_field_;
    Image transform_preview_source_;
    std::uint64_t transform_preview_generation_ = 1;
    bool transform_preview_pending_ = false, transform_preview_stamp_ = false;
    std::uint64_t stamp_view_generation_ = 0;
    std::shared_ptr<gui_forms::LiveSurface> stamp_view_image_;
    gui_forms::Rect stamp_view_destination_;
    std::uint64_t stamp_pixels_revision_ = 1, stamp_rendered_revision_ = 0;
    bool stamp_rendered_prepared_ = false;
    Point stamp_rendered_origin_;
    gui_drawing::PointF stamp_rendered_view_origin_;
    double stamp_rendered_angle_ = 0, stamp_rendered_zoom_ = 0;
    gui_forms::Rect stamp_rendered_viewport_;
    void begin_transform_preview(bool stamp = false);
    void end_transform_preview();
    enum class WarpMode { none, mesh, rotation, transform };
    WarpMode warp_mode_ = WarpMode::none;
    FloatingSelection warp_original_;
    ReshapeMesh reshape_mesh_;
    std::shared_ptr<const ConvWarpField> warp_field_, stamp_field_;
    Image stamp_preview_, hard_stamp_, stamp_basis_;
    bool adding_stamp_material_ = false;
    bool stamp_placement_ = false;
    Point stamp_placement_center_;
    std::uint64_t stamp_placement_revision_ = 0, stamp_placement_epoch_ = 0, stamp_preview_generation_ = 0;
    void composite_stamp(Image& target, const Image& base, Point point) const;
    Image stamp_placement_image() const;
    std::vector<Point> stamp_boundary_;
    gui_forms::ImageId stamp_image_;
    void publish_stamp_preview();
    std::uint64_t warp_generation_ = 0, stamp_generation_ = 0, stamp_source_generation_ = 0;
    bool warp_pending_ = false, warp_commit_ = false, warp_whole_image_ = false;
    bool stamp_pending_ = false, rotation_dragging_ = false;
    int mesh_node_ = -1;
    double rotation_pointer_start_ = 0;
    void initialize_warp();
    void start_rotation();
    void commit_warp();
    AffineMap rotation_map() const;
    gui_forms::Point rotation_handle() const;
    bool warp_pointer(const gui_forms::PointerEvent& event, Point point);
    void paint_warp_overlay(gui_forms::Painter& painter);
    void stamp_at(Point point, bool checkpoint = true);
    std::shared_ptr<PaintCanvas> canvas_;
    std::shared_ptr<gui_forms::Label> status_, cursor_status_, dimensions_status_, selection_status_;
    std::shared_ptr<gui_forms::Button> zoom_out_, zoom_in_, zoom_reset_, tool_size_status_;
    std::shared_ptr<gui_forms::TrackBar> zoom_slider_;
    std::optional<gui_forms::Point> cursor_client_;
    // The canvas view at the last view_moved, for the client offset a pan
    // moved the canvas's pixels by (a zero zoom: none yet).
    gui_drawing::PointF moved_view_origin_;
    double moved_view_zoom_ = 0;
    bool synchronizing_zoom_ = false;
    std::shared_ptr<Ribbon> ribbon_;
    std::shared_ptr<HelpBook> help_;
    // Plan Paint's help (forms/help.hpp make_help_system), shown in the
    // pane's docked viewer; made with the pane, attached with the window.
    std::unique_ptr<gui_forms::HelpBookSystem> help_system_;
    // Whether the pane has shown a page yet (the first opening shows the
    // welcome).
    bool help_page_shown_ = false;
    std::shared_ptr<EditorDialog> editor_dialog_;
    // The dialog's own window while it is open as one (a running
    // application); inactive for an overlay dialog (tests, hosts without
    // runtime windows). The serial makes a stale closed notice harmless.
    gui_forms::ApplicationWindowHandle editor_dialog_window_;
    std::uint64_t editor_dialog_serial_ = 0;
    EditorDialogKind editor_dialog_kind_ = EditorDialogKind::about;
    // A dialog window opened without a nested loop on a host that has none:
    // the editor's window refuses pointer input while it is open.
    bool editor_dialog_refuses_input_ = false;
    gui_forms::ApplicationWindow dialog_window_entry();
    bool open_modeless_dialog_window();
    void open_dialog_overlay();
    gui_forms::OverlayToken editor_dialog_popup_;
    gui_forms::FocusScopeId editor_dialog_focus_;
    std::vector<std::shared_ptr<gui_forms::Command>> commands_;
    std::vector<gui_forms::SubscriptionToken> subscriptions_, menu_subscriptions_;
    void rebuild_file_menu();
    gui_forms::ApplicationWindowHandle handle_;
    std::uint64_t next_dialog_id_ = 1;
    gui_forms::FrameRequestToken text_caret_frame_, selection_frame_;
    std::vector<std::vector<Point>> selection_contours_;
    std::vector<std::uint8_t> selection_contour_mask_;
    int selection_contour_width_ = 0, selection_contour_height_ = 0;
    void update_selection_contours();
    void paint_selection_contours(gui_forms::Painter& painter);
    bool text_caret_visible_ = true;
    int text_drag_ = -3;
    Rect text_drag_bounds_;
    Point text_drag_start_;
    void paint_atlas_overlay(gui_forms::Painter& painter);
    void paint_tool_preview(gui_forms::Painter& painter);
    // How far paint_tool_preview draws from the cursor, in canvas points; 0
    // when it may draw anywhere (path and curve rubber bands, the stamp, the
    // healing source), so the whole canvas repaints.
    double tool_preview_reach() const;
    // Repaints the tool preview where it was (at `previous`) and where it is now.
    void invalidate_tool_preview(std::optional<gui_forms::Point> previous);
    enum class SpiroDrag { None, Guide, Resize, Wheel, Lift, PegPending, Peg };
    SpiroDrag spiro_drag_ = SpiroDrag::None;
    Point spiro_grab_{}, spiro_pointer_{}, spiro_drag_center_{};
    double spiro_resize_scale_ = 1, spiro_resize_radius_ = 1;
    double spiro_lift_angle_ = 0, spiro_lift_offset_ = 0;
    bool spiro_lift_detached_ = false;
    Point spiro_lift_center_{};
    SpirographStroke spiro_stroke_;
    SpiroPeg spiro_carried_{};
    int spiro_origin_hole_ = -1, spiro_target_hole_ = -1;
    bool spiro_checkpoint_ = false;
    void paint_spiro_overlay(gui_forms::Painter& painter);
    bool spiro_pointer(const gui_forms::PointerEvent& event, Point point);
    int spiro_hole_at(Point point, bool empty_only) const;
    double spiro_grip_radius() const;
    void drop_spiro_peg();
    void paint_guide_overlay(gui_forms::Painter& painter);
    bool guide_pointer(const gui_forms::PointerEvent& event, Point point);
    std::optional<CurveKind> path_swap_kind_;
    int path_swap_segment_ = -1, path_swap_handle_ = -1;
    bool path_swap_checkpoint_ = false;
    bool path_swap_pointer(const gui_forms::PointerEvent& event, Point point);
    // The polygon editor's knobs (the Path tool, on a press): the primary
    // button drags a knob of a finished run (or of any run while editing
    // nodes) and splits a straight line it lands on with a new knob, which
    // it then drags; the secondary button removes a knob, refused where its
    // run would fall below its minimum. False when the press is not on a knob
    // or a line, and the tool's own handling goes on.
    bool path_knob_pointer(const gui_forms::PointerEvent& event, Point point);
    void paint_path_swap(gui_forms::Painter& painter);
    int hit_curve_handle(const CurveGeometry& geometry, Point point, double radius) const;
    int hovered_curve_handle(const CurveGeometry& geometry, double radius) const;
    int hovered_path_node() const;
    std::optional<CurveKind> guide_swap_kind_;
    int guide_swap_segment_ = -1, guide_swap_handle_ = -1;
    Tool guide_previous_tool_ = Tool::Pencil;
    bool guide_swap_pointer(const gui_forms::PointerEvent& event, Point point);
    int guide_node_ = -1;
    bool guide_moving_ = false, guide_connecting_ = false, guide_extending_ = false;
    Point guide_last_;
    Image paint_base_;
    bool begin_indexed_paint(Point point, bool secondary);
    void move_indexed_paint(Point point);
    bool indexed_gesture_ = false, indexed_checkpoint_ = false;
    unsigned indexed_entry_ = 0;
    std::vector<std::uint8_t> indexed_allowed_;
    void paint_segment(Point start, Point end);
    bool atlas_painting() const;
    void paint_text_overlay(gui_forms::Painter& painter);
    void text_pointer(const gui_forms::PointerEvent& event, Point point);
    void reset_text_caret();
    gui_forms::Rect text_caret_damage() const;
    // Shows the editor for the session `text.begin` just opened: empty, no
    // undo history, named for the session, focused.
    void start_canvas_text();
    // The editor's notices: a layout request (the text or the region's size
    // changed), a selection change, and its focus.
    void canvas_text_layout_requested(std::uint64_t revision);
    void canvas_text_selection_changed(const gui_forms::TextSelection& selection);
    void canvas_text_focus_changed(bool focused);
    // The editor's local coordinates from text-box display pixels.
    [[nodiscard]] gui_forms::ContentLayoutTransform canvas_text_view() const;
    std::shared_ptr<gui_forms::ContentTextEditor> canvas_text_;
    // The editor's region in canvas client coordinates (the bounding box of
    // the text box on screen); the Editor's arrange offsets it by the canvas.
    gui_forms::Rect canvas_text_region_{};
    gui_forms::ContentLayoutResult canvas_text_layout_result_ = gui_forms::ContentLayoutResult::accepted;
    Point start_, last_, current_, selection_offset_, handle_offset_;
    gui_drawing::PointF pan_origin_;
    gui_forms::Point pan_start_;
    std::vector<Point> lasso_;
    Image preview_;
    EraserStroke eraser_;
    MaterialStroke material_;
    DynamicBrushStroke dynamic_brush_;
    DitherBrushStroke dither_brush_;
    std::vector<std::uint8_t> dither_brush_mask_;
    TransformStroke transform_brush_;
    HealingBrush healing_brush_;
    StrokeStabilizer stabilizer_;
    CarpetStroke carpet_stroke_;
    bool shift_ = false, control_ = false, alt_ = false;
    int selection_edit_ = 0;
    int path_node_ = -1;
    Ink gesture_ink_, gesture_fill_ink_;
    bool dragging_ = false, moving_selection_ = false, preview_active_ = false, panning_ = false;
    bool handle_checkpoint_ = false;
    bool rotating_view_ = false;
    double rotation_grab_angle_ = 0, rotation_start_angle_ = 0;
    gui_forms::Point rotation_pivot_;
    gui_drawing::PointF rotation_document_pivot_;
    bool picker_pending_ = false, picker_secondary_ = false;
    bool placing_shape_ = false;
    gui_forms::PointerButton placement_button_ = gui_forms::PointerButton::primary;
    int curve_handle_ = -1;
    int resize_handle_ = -1;
    bool resize_selection_ = false;
    Point resize_start_;
    Rect resize_original_, resize_preview_;
    AffineMap shear_map_;
    std::vector<std::uint8_t> warp_coverage_;
    gui_forms::ImageId transform_image_;
    gui_forms::Rect transform_destination_;
    void update_transform_preview();
    void clear_transform_preview();
    bool resize_pointer(const gui_forms::PointerEvent& event, Point point);
    void paint_resize_overlay(gui_forms::Painter& painter);
    void update_status();
    void update_cursor_status();
    // Repaints what follows the canvas view besides the canvas: the rulers.
    void view_moved();
    void reveal_dialog_gallery(EditorDialogKind kind);
    // While a dialog has its own window the editor's window refuses pointer
    // input, as the original's modal dialogs made it do.
    void on_pointer_preview(gui_forms::PointerEvent& event) override;
    void zoom_slider_changed(double value);
    void status_clicked(gui_forms::ButtonBase& button);
    void command_invoked(const gui_forms::CommandInvocation& invocation);
    gui_forms::MenuItemSpec menu_item(const std::string& id, const std::string& text,
                                      const std::string& shortcut = {});
    static gui_forms::MenuItemSpec menu_separator(const std::string& id);
    void begin(Point point, bool secondary);
    void move(Point point);
    void render_move(Point point, bool shift, bool control);
    void pointer_move(Point point);
    // A shape tool's floating endpoint follows the pointer through GUI.Forms
    // preview availability (FramePublication, retained): the newest endpoint
    // waits for the canvas's window to grant a frame, and the canvas's paint
    // releases it. Any shape whose drag only moves its endpoint.
    [[nodiscard]] bool floating_shape_drag() const;
    friend class PaintCanvas;
    struct Endpoint final {
        Point position;
        bool shift, control;
    };
    using Publication = gui_forms::FramePublication<Editor, Endpoint>;
    void preview_endpoint(Publication::Grant grant, gui_forms::FrameTime presentation);
    Publication endpoint_{*this, &Editor::preview_endpoint};
#if defined(PLAN_PAINT_PREVIEW_LAB) && defined(_WIN32)
    std::shared_ptr<class RectanglePlane> plane_;
    bool draw_game_canvas(gui_forms::Painter& painter);
    void drop_plane();
    bool offer_plane_{};
    bool fallback_{};
#endif
    void end(Point point);
    void release_gesture();
    // Says, in a model act's reply, that a floating shape was dropped.
    void report_floating_cancelled();
    void zoom(double factor, gui_forms::Point anchor);
    void copy();
    void paste();
    void edit_color(bool secondary);
    bool can_replace();
    gui_forms::HostServices& services();
    void error(const std::string& message);
    // Print and page setup through GUI.Forms' print service (PrintDialog
    // over the host's print facility).
    gui_forms::PrintDialog& print_dialog();
    void print_picture();
    void page_setup_picture();
    void on_print_closed(const gui_forms::PrintDialogResult& result);
    gui_forms::HostDialogResult dialog(gui_forms::HostDialogRequestPayload payload);
    gui_forms::Point screen(Point point) const;
};
} // namespace paint::forms
