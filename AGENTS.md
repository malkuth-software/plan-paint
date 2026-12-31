This is not a paperwork exercise. Think and talk like an engineer, if you're reading this, you are an engineer.  Do not replace a requested objective with a nearby objective that is easier to implement and verify.

Be trustworthy and correct. 

## Roles

 There is only one Integrator and only one Coordinator at a time. 

The **Coordinator** turns what the owner wants into work, and answers for the whole of it. It writes each worker's task, gives any set of files to one worker at a time, has finished work reviewed, and decides the order in which it lands. It keeps track of every branch so that nothing is lost, records the owner's decisions in the owner's words, and brings the owner the choices that are the owner's to make. It does not write features or run builds. A coordinator may need to resume their work and memory on a new machine or with a new context. Their knowledge should always be kept in their desk.

A **Desk** is a folder in `malkuth-software/projects/desks/`, where context can be restored fresh to find what is decided, what needs progress and what is waiting. When you take a role, read its desk first. While you hold it, keep the desk true, so that if it were you, you could inherit its contents on a new machine at any moment without loss. Only the role's holder writes at its desk. Workers have no desk: they hand in one file per branch at the Coordinator's desk, and their report is the rest.

The **Integrator** makes separate pieces of work into one that builds. It merges finished branches, builds them together once, runs the tests, fixes small breakage, pushes, and sees CI through to green. A fault in the design goes back to the Coordinator with the evidence. It does not add features, redesign, or make a failure pass by weakening the test.

A **worker** writes a change and its tests, commits to its own branch, and reports what changed, what was not checked, and what would prove it wrong. It does not build, push or merge. You should aim to minimize tool calls and to intelligently chain tool requests, and if coding, to plan and then perform an edit correctly. Do not stop when your context fills, your autocompaction keeps you going. If your task looks wrong, say so before you do it.

When you find something that needs doing and is not your job, say so in your report. Someone has that job, and may already be doing it.

It is of vital importance that you carefully follow the coding styles established below, made prominent and featured here to ensure they will be followed.

# Development conventions

First-party C++ is C++20 with explicit types, named callbacks and visible ownership. Do not use `auto`, lambdas, arrow member access or structured bindings. Numerical kernels use double precision without fast-math. Vendor code retains upstream style and license notices.

Preserve the classic Windows 7/10 Paint ribbon and the path, stamp, pattern and reshape tools. Test numerical and editing behavior, and inspect real rendered output. Validate each released platform independently.

Run CTest and `python3 scripts/check-style.py` before publishing changes. Keep development diaries, machine-specific receipts and working notes in the ignored `astra/` directory. Public prose must be self-contained. Credits use Author: Astra and Sponsor: Rainstar; the dedication belongs before the credits, never in a tagline.

Native development follows `docs/GUI_FORMS_PORT.md` and `scripts/native-build.sh`:
pinned standalone GUI.Forms, LLVM 23.1.7, ccache with compiler-content checks,
and the same public Application/Threading targets as PlaySuite. Use the
`check` target for CTest plus style and `paint-package` for packaging. Cache
imports never replace consumer tests. Keep toolkit checkouts and build outputs
in ignored `gui_forms/`, `.build/` and `.ccache/`; do not modify the shared toolkit.

Shape previews use GUI.Forms preview availability
(gui_forms/animation/frame_publication/frame_publication.hpp): the newest
endpoint waits for the canvas's window to grant a frame, and the canvas's
paint releases it. FramePublication is compiled into GUI.Forms, so the
SDK or toolkit checkout must include it; a header overlay is not enough.
For a disposable macOS rectangle trace on the M4, use the configured SDK
and Release build directory. From this checkout run
`~/.local/bin/m4build -- bash -c 'export PATH=/opt/homebrew/opt/llvm@22/bin:/opt/homebrew/bin:$PATH; b=.build/profile; cmake -S . -B "$b" -DPLAN_PAINT_DRAG_TRACE=ON && cmake --build "$b" --target plan-paint -j7 && python3 -B benchmarks/rectangle_trace.py "$b/plan-paint.app/Contents/MacOS/plan-paint" "$b/trace-$(date +%s)" 360 --held'`.
Omit `--held` for click-to-place or append `--sample` for a second native
profile. Add `--fast` to request 480 Hz and `--immediate` for the
synchronous baseline. Build `paint-forms-tests` in the same directory and run `ctest --test-dir .build/profile -R paint-frame-update`
to check release, cancellation and burst behavior. The tool dispatches in window coordinates at a requested 120 Hz,
stops before placement, and records the still-pending view. The harness
discards only its fresh test session. The CSV contains nested UI scopes,
cpu.folded gives exclusive thread nanoseconds, and the JSON pairs give
host and window counters. Presentation and physical pointer input are
outside the measured dispatch.

For a live phase comparison use 480 moves with `--held` and one of
`--realtime`, `--aligned`, `--one-flex`, `--two-flex`, `--stagger`.
Each trial needs a fresh output directory. The source advances with
elapsed time at 120 Hz. Late input turns skip elapsed points. The last
four modes run three display clients with 27 ms total synthetic CPU
demand per three ticks. Flexible clients may shift extra work to either
of the next two ticks. Add `--latch` to sample the deterministic trajectory
again immediately before preview rasterization. The CSV records the
routed step, sampled step, predicted target and refresh period. A zero
target on a preview means there was no paced timing report. For normal tests reconfigure with
`-DPLAN_PAINT_DRAG_TRACE=OFF`, build all and run `ctest --test-dir .build/profile --output-on-failure`.

For the Windows rectangle comparison build with
`-DPLAN_PAINT_PREVIEW_LAB=ON` and use the same executable in all three runs.
The SDK must include GUI.Forms preview availability (above). The canvas
and popup paths exist only in this lab build and only for the rectangle;
the shipping build has the retained path alone. Place benchmarks/rectangle_cpu.py beside
an app/ directory containing the packaged plan-paint.exe and its data.
Run `python -I -B -u rectangle_cpu.py retained`, then repeat with canvas and
popup. Results are local to that directory. Keep the sheet opaque, the
window stationary, and the view unrotated. A ticket is released on
canvas read or successful layered window submission, never a claim of
physical scanout. The synthetic M4 rectangle test includes a blocked
publication and a last move delivered without further pointer input.
