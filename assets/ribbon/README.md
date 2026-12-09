# Ribbon artwork

These SVGs derive from Rainstar Paint's existing `classic_icon` vector artwork,
with optical-size shape contours for the GUI.Forms ribbon. The build reads them
once with stx_svg's pack tool into one pack embedded in the program; the ribbon
bakes each icon at the window's scale for its 16, 24 or 32 logical pixel slot.
The shape drawer uses the 24-pixel set; small ribbon slots use the 16-pixel set.

Regenerate from the repository root after configuring the GUI.Forms build:

```sh
python3 scripts/export-ribbon-icons.py
cmake -S . -B build-forms
cmake --build build-forms --target paint-export-ribbon-icons
build-forms/paint-export-ribbon-icons "$PWD"
cmake --build build-forms
```

The pack is regenerated whenever an SVG here changes
(`<build>/generated/ribbon/ribbon_icon_pack.inc`); the program needs no asset
paths at run time.
