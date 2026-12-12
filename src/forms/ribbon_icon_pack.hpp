#pragma once
// The ribbon's icons (DESIGN_OUTPUT_FIRST.md, Q7): the SVG files under
// assets/ribbon/<size>/<icon>.svg, read once at build time by stx_svg's
// pack tool into one pack embedded in the program (cmake/GUIFormsFrontend
// .cmake), opened here with no SVG parse, and baked at the window's scale
// when a ribbon tab asks for them (Ribbon::icon).
#include <gui_forms/resources/vector_drawing/vector_drawing.hpp>

#include <memory>

namespace paint::forms {

// The drawing of ribbon icon `icon` (0 to 24, or 100 plus a shape) at
// logical `size` (16, 24 or 32), or null where the pack holds none.
std::shared_ptr<const gui_forms::VectorDrawing> ribbon_icon_drawing(int icon, int size);

} // namespace paint::forms
