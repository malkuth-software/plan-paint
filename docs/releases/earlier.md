# Plan Paint: earlier releases

Release notes for 1.0.0 and the 0.3 series, moved here from the README. Later releases have their own pages in this folder.

## New in 1.0.0

Plan Paint is the new name of Rainstar Paint. The native GUI.Forms application is the primary and only released frontend. The SDL/ImGui version is deprecated and retained solely for historical comparison. Version 1.0 includes the new application icon, refreshed in-app help, interface hue controls, atomic saving and crash recovery.

- Fill → Use gradient opens a Gradients ribbon with twelve presets, 2–32 draggable color stops, linear angle and circular modes, independent stop colors and transparency. Gradient fills respect connected regions, selections and guides. See [gradient fills](../GRADIENTS.md).

- Selection dithering and posterization use refined OKLab palettes. Dithering also fits how palette colors mix, preserving more tonal range while discouraging harsh, unrelated color speckles.
- Crosswind transports only color error the palette can represent, preventing accumulated fringes and ripples. Weave, Scrambled and Drift retain their distinct lattice patterns.
- Existing artwork with no more colors than requested stays exact, including rare and narrow repeating colors. Palette sampling no longer uses a fixed stride through the source image.
- The dithering brush's brightness/saturation switch no longer overlaps the stabilizer field. Its drawing behavior is unchanged.

## New in 0.3.9

- Paint-authored tool cursors have precise contact points and native fallbacks. Magnifier and stamp previews remain unobstructed.
- Spirograph has translucent guides and inserts, component catalogs, movable ink pegs, and per-peg brush media. Gel pen adds a solid stroke with subtle variation and glints. The apparatus follows the same dismissal rules as ordinary guides.
- Materials adds classic tiled patterns and a separate custom pattern canvas with its own size, undo history, and saved tile.
- Selection → Dither / posterize offers Crosswind, Weave, Scrambled, Drift, and plain posterization with 2–32 colors, a prepared preview, preserved alpha, and one-step Undo.
- Brushes → Dithering brush softly scatters changes toward the center of its disk. Use neighborhood half-blending, or enable light brightness/saturation noise in the Tool ribbon. Existing pixels supply the colors; active selections remain protected.

See [Spirograph](../SPIROGRAPH.md), [custom patterns](../CUSTOM_PATTERNS.md), [tool cursors](../CUSTOM_CURSORS.md), and [dithering](../DITHERING.md).

## New in 0.3.6

- **Freehand shape** in the Path menu closes and paints a drawn outline on release, using Edge, Fill, Primary and Alt materials.
- **Magic wand** selects similar colors across the whole canvas, including disconnected islands.
- **Optional working-view rotation** is off by default. Enable its canvas-corner grip in Settings, drag to rotate, and right-click to return to the original pixel view. Drawing stays in original document coordinates; view rotation adds no image-history step.
- Arrow keys pan; Shift pans farther. Alt+arrows retain selection nudging and atlas navigation. The hand-held color picker sets Primary or Alt on click and pans when dragged.
- The Eraser icon contains its operation menu; the Eraser tab retains effect controls. Custom size follows 64 px in the size menu, accepts 1–1024 px, and is also available from the status bar.
- Prepared transform previews use CONV point synthesis; committed affine and mesh transforms integrate destination pixel areas. Resizing integrates each changed axis while preserving unchanged dimensions.
- Rotated-view images publish before native painting to prevent flashing. View updates are batched, workers are reused, and stamp preparation survives repeated placement.

The optional rotated view samples stx_conv's CONV surface (without the bubble refinement): five admitted currents per pixel cell of every row, with each sample computed from the 8 by 8 pixels around it. An edit recompiles only the cells that read a changed pixel, and the view updates only near the edit, so the rotated view follows strokes at once. The surface holds about 256 bytes a pixel; pictures above four megapixels, and pictures under 2 by 2 pixels, show direct pixel samples. The original canvas pixels are never replaced by the rotated view.

## New in 0.3.5

- Canvas selections persist across tool changes and constrain drawing, fill, brushes, stamps, erasing, shapes, paths and text. Lasso holes stay protected; fill cannot cross unselected space to reach a separate island. Escape deselects.
- Pasted images remain floating above the canvas and do not constrain painting underneath. Copy and move use the current selected artwork; Undo and Redo retain the selection with the edit.
- Four gold edge handles skew selected artwork and its mask. Top and bottom handles slide horizontally; side handles slide vertically, keeping the opposite edge fixed.
- Lines and preset shapes default to click, move, click. File > Settings > Lines and shapes retains click, hold, release as a saved option. Escape or right-click cancels an unfinished shape.
- Ctrl-centered drawing extends to closed shapes. Rectangles and similar shapes grow symmetrically; circles, stars and regular polygons grow by radius.

## New in 0.3.4

- Carpet generates native fiber textures with twelve presets and ten controls, from velvet pile to tangled felt. Open the Brushes arrow and choose **Carpet generator…**.
- Optional Horn hillshade adds relief to the fabric color. Dye color and a new-fiber seed control are included.
- Twelve fabric backings are available in Settings; the original grey-blue backing remains unchanged.
- Occluded fiber samples are rejected before intersection work, and the shadow pass omits unused surface calculations. Painting uses a cached tile; generation scratch and per-gesture coverage storage are released after use.
- Experimental state tracking, momentum damping and sparse smoothing are archived outside the application. The conventional stabilizer remains available.

See [Carpet textures](../CARPET.md) for the controls, renderer and measured optimization.

## New in 0.3.3

- Selected tools and toggled command buttons use a gold fill.
- Primary and Alt stay independently selectable, including with a solid Primary. Right-click drawing uses Alt, and Alt carries body remains available for shapes and paths.
- Translucent Primary and Alt color boxes show an opacity percentage in their lower-right corner. The number uses the opaque RGB color's complement with a contrasting outline. Fully opaque colors have no badge; fully transparent colors show 0%. Intermediate values round to 1–99% so neither endpoint is mistaken for translucency. Tooltips and accessibility descriptions include the exact alpha byte out of 255. The badge describes the selected color, independently of brush texture, pattern gaps or No Color.
- Removed Flux knots from the Mix brush effects.
- Text caret blinking repaints the caret area instead of the whole canvas.

## New in 0.3.2

- Blue button faces at rest, darker selection and restored raised/pressed relief.
- Clicking Guide again unsets it. Cut with a guide and no pixel selection preserves the image, clipboard and history.
- Guide has Edit guide, Swap segment (Bézier or Arc) and Unset guide commands, with editable curve handles.
- Moss, brown and tan surrounds use a quieter, finer cloth texture inspired by pool-table felt.

## New in 0.3.1

The Royale Cobalt interface adds light raised controls, layered tabs and inset material trays. Collapsing the ribbon keeps the artwork stationary. File > Settings offers moss, brown and tan felt, plus matte slate, clay and ivory backings; the original pale backing remains the default. About Plan Paint now uses an in-house dialog. This release also fixes pencil strokes, path and Guide junctions, additive and subtractive lasso regions, stamp material capture, and the color picker.

The source includes the [new painting and lettering tools](../PAINTING_TOOLS.md): additive, Mix and Heal brushes; guides and tightening lassos; atlas texture painting; poster lettering; and RGB/OKHSL palettes.

The [file and codec audit](../SECURITY_AUDIT_2026-09-19.md) and [memory-leak audit](../MEMORY_LEAK_AUDIT_2026-09-19.md) describe the hardening changes, exercised paths and remaining platform evidence limits.

