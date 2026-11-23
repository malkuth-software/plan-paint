To the Holy One, blessed be He, from whom all good things come. We dedicate this work in gratitude for the nourishment that sustains human life, the energy that powers our tools, and the opportunity to weave information into works of use and beauty.

# Plan Paint

[![Native platform builds](https://github.com/malkuth-software/plan-paint/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/malkuth-software/plan-paint/actions/workflows/build.yml)
[![Latest release](https://img.shields.io/github/v/release/malkuth-software/plan-paint)](https://github.com/malkuth-software/plan-paint/releases/latest)
[![License: PolyForm Noncommercial 1.0.0](https://img.shields.io/badge/License-PolyForm%20Noncommercial%201.0.0-blue.svg)](LICENSE)

A free, native paint program for Mac, Windows and Linux, with the familiar Windows 7/10 Paint ribbon. Make a meme, sketch an idea, or finish a picture: crop, caption, draw polygons, adjust curves and paint with a brush. Plan Paint keeps everyday drawing tools close at hand, with a clear interface built for direct editing.

![Plan Paint showing a landscape made with polygons, an editable curve and watercolor](assets/screenshots/macos-home-1.1.jpg)

Plan Paint on an Apple Silicon Mac. This picture was drawn in the native application with filled polygons, a Bézier curve and watercolor strokes. [Explore the illustrated guide and screenshots](https://paymenottowork.com/plan-paint/).

## Why Plan Paint

- **The Paint ribbon, off Windows too.** Microsoft Paint comes with Windows, and Paint.NET is, in its own words, "image and photo editing software for PCs that run Windows" ([paint.net](https://paint.net/)). Someone who learned those tools on Windows has had to learn a different program on a Mac or on Linux. Plan Paint keeps the Windows 7/10 ribbon layout and the same tools on all three systems, and each release is tested on each of them before it is published.
- **One small download, nothing else to install.** The program carries its own toolkit, fonts and image codecs, and imports only the operating system's libraries; each package script refuses a program that imports anything else (`scripts/check_system_libraries.py`). The latest packages are 12 to 16 MB. Linux packages use the desktop's own X11 (or XWayland) and C library and never download or install packages when launched.
- **Quiet when you are not drawing.** The interface renders on the CPU and presents only the areas that changed; an idle window waits for input. The drawing workflow needs no account or network connection.
- **Careful with files.** Formats whose available decoders are unsafe for untrusted files are refused (GIF), SVG filters and embedded images are rejected so a picture cannot read local files, saving is atomic, and crash recovery keeps your work. The [file and codec audit](docs/SECURITY_AUDIT_2026-09-19.md) and the [memory-leak audit](docs/MEMORY_LEAK_AUDIT_2026-09-19.md) record what was checked and what remains.

Plan Paint is built on [GUI.Forms](https://github.com/malkuth-software/gui_forms), the toolkit it was written alongside.

## Download

| Platform | Download | Requirements |
| --- | --- | --- |
| Apple Silicon Mac | [Latest release: macOS installer](https://github.com/malkuth-software/plan-paint/releases/latest) | macOS 14 or newer. Download the `macos-arm64.pkg`, install, then open Plan Paint from Applications. |
| Windows x64 | [Latest release: portable ZIP](https://github.com/malkuth-software/plan-paint/releases/latest) | Download the `windows-x64.zip`, extract the folder and run `plan-paint.exe`. |
| Linux x64 | [Latest release: portable archive](https://github.com/malkuth-software/plan-paint/releases/latest) | Download the `linux-x64.tar.gz`. Ubuntu 24.04 or a compatible newer glibc system, with X11 or XWayland. Extract the complete folder and launch `Plan Paint`. |
| Linux ARM64 | [Latest release: portable archive](https://github.com/malkuth-software/plan-paint/releases/latest) | Download the `linux-arm64.tar.gz`; the same Linux requirements apply. |

[Release notes and SHA-256 checksums](https://github.com/malkuth-software/plan-paint/releases/latest) · [Report a problem](https://github.com/malkuth-software/plan-paint/issues)

Every successful main build publishes all four tested packages and `SHA256SUMS` as a numbered release. Publication waits for every platform's tests and packaged startup checks. PR builds produce Actions artifacts without publishing.

The Mac application is ad-hoc signed; its installer is unsigned and has no Developer ID notarization. macOS may require approval in **System Settings → Privacy & Security**. “Windows 7/10” describes the Paint interface; Windows 7 operating-system compatibility has not been verified. Native Wayland without XWayland and mixed-DPI Linux displays are not supported.

Release notes: [1.1.4](docs/releases/1.1.4.md), [1.1.3](docs/releases/1.1.3.md), [1.1.2](docs/releases/1.1.2.md), [1.1.1](docs/releases/1.1.1.md), [1.1.0](docs/releases/1.1.0.md), and [1.0.0 and earlier](docs/releases/earlier.md).

## Accessibility and languages

GUI.Forms publishes Plan Paint's controls to the accessibility services of macOS, Windows and Linux; end-to-end testing with assistive devices is still in progress ([accessibility and platform validation](docs/ACCESSIBILITY.md)). Settings → Canvas controls provides drawing coordinates, movement steps, separate Start stroke and Finish stroke actions, and checkbox alternatives to held modifiers. English is compiled in, and 22 external [language packs](languages/README.md) cover menus, tools and the in-app guide; bundled fonts cover Arabic, Hebrew, Indic scripts and CJK text.

## Make something

- **Draw and paint.** Pencil, twelve brushes, 37 shapes (including a constrained circle, Bézier and Arc), flood fill, eraser, eyedropper and adjustable outlines. Use solid colors or eighteen two-color patterns.
- **Bend a curve.** Choose Bézier or Arc, then click the two endpoints of its starting line, or drag when that option is enabled in Settings. Bézier has one control handle from each end; Arc has one middle handle. Drag them repeatedly to adjust the curve. Undo and Redo retain the controls. Escape or choosing another tool releases them and keeps the accepted drawing; a lone first click is cancelled without leaving a mark.
- **Edit sprite sheets.** Set rows and columns in Atlas, choose a sprite from the ribbon, and use Left / Right to step through frames. Ctrl-click holds a sequence; Expand gallery preserves the sheet’s two-dimensional arrangement. Save writes the complete sheet.
- **Edit pictures.** Rectangular and free-form selections, crop, copy/paste, resize, rotate, flip and undo/redo. Drop an image into the window to place it as a movable selection.
- **Add text and color.** Move and resize text boxes, toggle word wrap, and choose a font, size, bold, italic, underline or strikeout. Place or cancel from the floating toolbar. Mix colors with RGB, hex or OKLab controls and save twenty-nine custom swatches beside a permanent transparency swatch.
- **See before you mark.** The pencil previews its exact pixel, the round pink eraser offers hard and soft edges, and the magnifier enlarges the hovered region. Click to zoom around the pointer, up to 1600%.
- **Work with materials.** Procedural watercolor, oil, bristles, crayon, graphite, pastel and charcoal respond to paper tooth, grain scale and paint load. Choose independent Primary and Alt brushes and patterns together in the Materials ribbon. No Color makes either material transparent.
- **Control the workspace.** Click the selected ribbon tab to collapse or reopen it. File > Settings saves the wheel and trackpad scroll distance; scrolling keeps the viewport center within the canvas.
- **Follow a path.** Connect new segments to any earlier junction and keep drawing through loops. Enable **Edit nodes** in the Path controls to move junctions with a left-drag; the active node is highlighted. Click an existing curved segment to reveal its handles without converting it. Right-dragging a junction also works. Turn Edit nodes off, or choose **Continue path**, to add segments again. Click a junction to begin a branch, or click empty canvas to begin another run after right-clicking to end the current one. **Undo** removes one node and its segment at a time; **Redo** restores them. **Escape** or choosing another tool releases the nodes.
- **Stamp an object.** Choose from 39 stamp masks, including stars, arrows, hearts, callouts and curves, and print repeated copies. **R** rotates, **Shift+R** rotates backward, and **+ / −** changes size. Drag the Scale and Angle labels in the Stamp ribbon to scrub their values. **Right-click**, **Escape**, or **Stamp → Lift a new stamp** clears the sample so the next click chooses another source.
- **Insert a sticky note.** Choose **Home → Stamp → Sticky note** to insert a blank paper note directly on the canvas, ready to type. Its **Sticky note** ribbon contains the font controls, ten paper textures, paper color, padding, width and height. **New paper** varies the texture. Type, select, copy, paste and undo text as in the ordinary text editor; drag the move handle or resize its edges. **Fit height** sizes the note to its text. Click outside, select another tool, or use **Apply** to finish it as one undoable pixel edit; **Escape** or **Cancel** discards it. There is no note-creation popup. Applied notes are ordinary pixels, with no layers or persistent text objects. Paper settings remain available during the editing session.
- **Soften geometry corners.** Use **Corner radius (px)** in the Shape or Path ribbon to round corners in both outlines and fills. Zero keeps sharp corners. The radius is limited automatically on short edges, and open path endpoints stay in place. The setting travels with editable path geometry and uses the same Primary or Alt drawing behavior as other shape settings.
- **Style shapes and paths.** Choose **Solid**, **Dashed**, or **Dotted** in **Stroke style**. Spacing follows the outline through bends, and the interior fill stays continuous. **Organic** adds smooth hand-drawn variation from 0 to 3; zero keeps the exact original contour. **Vary** chooses another repeatable variation. The fill follows the same varied edge, open endpoints stay fixed, and retained path edits preserve their styles and variation through Undo/Redo.
- **Mark connector ends.** Lines, arcs, Bézier curves and open paths have independent **Start marker** and **End marker** choices: open arrow, hollow triangle/diamond/circle, bar, exactly one, many, zero-or-one, one-or-more and zero-or-more. Cardinalities use bars, circles and crow's feet. Markers follow the endpoint tangent, scale with stroke width and shrink to fit short paths. They remain solid when the shaft is dashed or dotted; hollow symbols leave the artwork beneath them visible. Closed shapes omit markers, and closed paths disable their controls. Markers are part of the same pixel edit and retained path history as the line.
- **Turn and reshape.** Drag the round handle at a selection's upper-right corner to rotate freely; hold **Shift** for 15-degree steps. Lasso an object and choose **Selection → Mesh** to stretch it with control points.

**F1** opens the yellow help sidebar, with step-by-step instructions and keyboard shortcuts.

Print and page setup use native system dialogs on Mac and Windows. Linux provides paper, orientation, margin, printer and copy controls, and submits PostScript to a configured CUPS `lp` service. Scanner capture and desktop backgrounds use available operating-system services. On Mac and Linux, scanner capture opens a separate application; save the scan there, then drop it into Paint.

### Image formats

| Open, paste or drop | Save |
| --- | --- |
| PNG, JPEG, direct-color BMP, uncompressed RGB/RGBA TIFF, TGA, WebP, AVIF, SVG, ICO, CUR; HEIC/HEIF on macOS | PNG, JPEG, BMP, TIFF, TGA, multi-size ICO and CUR |

PNG, TIFF and TGA preserve transparency. JPEG and BMP flatten onto white. GIF is not accepted because the available decoder is unsafe for untrusted files. WebP, AVIF and HEIC/HEIF are import-only and save to another supported raster format; HEIC/HEIF uses the codecs available through macOS ImageIO. Paletted BMP and compressed, tiled, grayscale or multi-page TIFF imports are also rejected; convert them to PNG first. SVG is rasterized on import with LunaSVG, including text, clipping, masks and gradients. Filters and raster `<image>` elements are rejected so SVG cannot read local files or reach LunaSVG's older embedded image decoder. Animated WebP and APNG are rejected.

ICO and CUR open every stored size and select a contextual **Icon** ribbon with image, color/alpha and production commands. The representation strip shows dimensions and source/save formats; Home retains the painting tools and Atlas retains sprite-grid editing. CUR retains per-image hotspots, editable numerically or by clicking the canvas. Save As from a picture offers standard icon sizes. Legacy AND/XOR cursor pixels are retained; these background-dependent pixels cannot be combined with partial-alpha pixels in one legacy bitmap. Erase or paint over XOR pixels before lifting selections or resampling; exact flips and quarter-turns retain them. Exporting an ICO/CUR entry to a regular raster format exports the current image; saving the container retains every entry.

Icon and cursor size generation defaults to adding missing sizes while preserving existing artwork. Choose replacement or an exact profile explicitly, review each image change and upscaling warning, then apply the complete operation with one Undo step. Untouched imported PNG/DIB representations retain their original payloads on save, including indexed images. Atlas identifies each source format and shows the current image's planned save format. See [icon and cursor production](docs/ICON_EDITING.md).

**Atlas → Compare…** previews icon and cursor representations on light, dark, checkerboard, transparent or primary-color backgrounds. Choose actual display pixels or an enlarged view, configure a labeled contact sheet, and export it as PNG without changing the source document or its Undo history.

**File → Browse assets…** browses ordinary artwork folders with search, type filters, bookmarks and an image preview. Inspect individual ICO/CUR representations, open the complete file, copy its path, or use one representation with the existing Stamp tool. Browsing preserves the current document; stamping changes pixels only when placed. See [icon production and asset browsing](docs/ICON_EDITING.md).

**Atlas → Export…** writes separate PNGs for all representations, the current image or a selected sequence. Review filenames and choose Skip, Rename or Replace for existing destinations before running. Same-size variants keep distinct names; cancellation and per-file results remain visible, with a JSON report available to save.

**Icon → Alpha tools…** inspects the current icon or cursor image's opacity, copies it as a grayscale image, and previews a pasted replacement mask. Resizing a mismatched mask requires an explicit choice. Apply changes alpha while preserving RGB, including hidden colors, with one Undo step; other representations stay intact.

**Icon → States…** previews normal, hot and disabled icon families with adjustable saturation, brightness and opacity. Choose all images, the current image or a selected sequence; compare each result and export a separate ICO or CUR without changing the source. Optional indexed output reports alpha conversion per image. Unsupported representations remain visible in the report and block incomplete family exports. See the [state recipe and export contract](docs/ICON_EDITING.md#normal-hot-and-disabled-icon-families).

**File → Batch production…** and **Icon → Batch…** process multiple files through a reviewed output manifest: convert images to ICO, normalize ICO/CUR sizes, generate state families, or export representations to PNG. Add files through the native picker or queue assets from the browser. Choose a destination and collision policy, review before writing, cancel between outputs and save a JSON result report. File jobs preserve the document and its Undo history. See [multi-file batch production](docs/ICON_EDITING.md#multi-file-batch-production).

**Icon → Palette…** previews 1-, 4-, and 8-bit conversion with an explicit alpha threshold, matte color and optional Floyd–Steinberg dithering. Apply changes only the current representation with one Undo step. Its indexed DIB payload survives saving until further painting returns that image to RGBA output.

Atlas uses flat canvases with a maximum of 4096 grid cells. Filename tokens such as `sprite`, `spritesheet`, `atlas`, `tileset`, `walk` and `idle` automatically offer grid setup; any picture can use Atlas manually. Rows and columns come first, with optional margins and spacing. Unused edge pixels are preserved. Grid setup and navigation do not change the picture, and edits participate in undo/redo across frames. Leave grid to resize or crop the whole sheet.

### Transform limits

Free rotation, transformed stamps and reshape use a continuous CONV field compiled from the original selection. Rotation and selection resizing follow the pointer immediately using a display-only preview; releasing commits the CONV result from the original pixels. The field is the same CONV surface the rotated view samples; it is prepared in the background, in well under a second for a megapixel. A source selection is limited to four megapixels because the double-precision surface holds about 256 bytes a pixel. Unchanged stamps are ready immediately without preparing a transform. Normal editing supports up to 100 megapixels, subject to available memory; undo history is bounded to approximately 256 MiB.

Reshape uses a triangle mesh and rejects folds. Final antialiasing uses bounded numerical sampling; very strong reductions and very thin features can still alias. The implementation follows the [CONV research](https://github.com/falseywinchnet/papers_please/blob/main/conv_paper_composed.tex).

## Build

Development builds use **C++20**, **LLVM 22.1.8**, **CMake 3.25+**, Ninja and
Python 3.11+. The standalone GUI.Forms source and its published compiler caches
are pinned in `third_party/gui-forms.lock.json`. Paint consumes the standard
`GUIForms::Application` and shared `Threading` targets. The image codecs
(libtiff, libwebp, dav1d under libavif) are built statically from pinned
sources, so the program imports only system libraries.

See [Native build and platform notes](docs/GUI_FORMS_PORT.md) for prerequisites,
cache imports, macOS runtime handling and the complete platform commands.
With the matching compiler and dependencies installed on Windows:

```sh
python3 scripts/fetch-gui-forms.py
python3 scripts/restore-toolkit-cache.py windows-x64
sh scripts/native-build.sh configure windows-x64
cmake --build .build/native/app --parallel 2
cmake --build .build/native/app --target check
cmake --build .build/native/app --target paint-package
```

The [build workflow](.github/workflows/build.yml) runs separate native Windows
x64, macOS arm64, Linux x64 and Linux arm64 jobs. New Linux builds target Ubuntu
24.04's ABI; existing release downloads above retain their original requirements.
The normal canvas uses an opaque GUI.Forms live buffer at physical pixel
resolution while preserving document transparency and nearest-neighbor zoom.

Tests cover image editing, formats, numerical transforms, transparency, real UI input, display scaling and idle rendering. Run `python3 scripts/check-style.py` before submitting a change. Optional `RAINSTAR_BENCHMARKS=ON` and `RAINSTAR_COMPILER_REPORTS=ON` produce a timing/checksum harness and compiler assembly reports.

## The name

> "For I know the plans I have for you, declares the LORD, plans to prosper you and not to harm you, plans to give you hope and a future."

— Jeremiah 29:11

## Credits and license

**Author:** Astra

**Sponsor:** Rainstar

Original code, documentation and artwork are copyright © 2026 joshuah.rainstar@gmail.com. You may use, study, modify and share the software, pursuant to the terms in [LICENSE](LICENSE) (PolyForm Noncommercial License 1.0.0). Dependencies retain their [third-party notices](THIRD_PARTY_NOTICES.md).

Plan Paint is an independent implementation. Microsoft and Windows are trademarks of Microsoft Corporation; no Microsoft Paint source code or icon assets are included.

The native application is implemented in `src/forms/`; shared image editing and file-format code live in `src/`. The earlier comparison interface remains in `src/app*` and is excluded from the default build. See [resource measurements](docs/PERFORMANCE.md) for package, startup and memory details.

