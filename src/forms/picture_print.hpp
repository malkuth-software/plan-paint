#pragma once
// Printing a picture through GUI.Forms' print service (PrintDialog over the
// host's print facility): the picture as the one sheet of a job.
#include "image.hpp"
#include <gui_forms/components/print_dialog/print_dialog.hpp>
#include <cstddef>
namespace paint::forms {
// Device pixels a logical unit the picture's own pixels stand for: the
// sheet is the picture at 300 pixels an inch, so a facility that renders
// at 300 dots an inch gets the picture's pixels as they are.
inline constexpr double picture_print_scale = 300.0 / 96.0;
// The picture composited onto white paper, rendered at the scale each
// facility asks for (nearest pixel).
class PictureSheets final : public gui_forms::HostPrintSource {
  public:
    explicit PictureSheets(Image picture);
    // The sheet's size in logical units.
    gui_forms::Size sheet() const;
    std::size_t sheet_count() const override;
    bool render_sheet(std::size_t sheet, double scale, gui_forms::HostImage& image) override;

  private:
    Image picture_;
};
} // namespace paint::forms
