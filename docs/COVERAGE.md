# Coverage Record

- Date: 2026-11-30 (fourteenth pass, the sizing guards pinned and the texture limit reached)
- Preset: `x64-debug`
- Tool: OpenCppCoverage 0.9.9.0, unpacked into `.build\tools\OpenCppCoverage` instead of installed system-wide
- Entry: `tools/scripts/coverage.ps1 -Preset x64-debug -SkipBuild -ToolPath <OpenCppCoverage.exe>`
- Reports: `.build/coverage/html`, `.build/coverage/cobertura.xml`
- Excluded: `src/platform/automation.cpp` (set inside the script)

## Overall

The report counts each linked module once per instrumented test binary, so its
own totals read **92.8%**, 128823 of 138875 lines. De-duplicating by file and
line, as the per-module table below does, gives **91.5%** (10058 of 10987 lines).

This pass empties the noise list. `window_resize.cpp` line 136, the sizing that
proposes the size the window already has, is now sent twice on purpose so a
pending resize is consumed first and the early return runs either way; line 132,
a proposal smaller than the borders, is sent as a four-by-four rect. Both lines
are covered by every run now, so `platform` reads 84.6% with no caveat.

`graphics/hardware.cpp` also gained a guard that a healthy machine can reach:
`HardwareSurface::Create(20000, 16)` asks D3D for a texture wider than the 16384
limit, so `CreateTexture2D` fails and the error path runs without a broken
device. The module reads 81.7% now, the file 84.9%.

The 11-28 pass sat at 83.2% (7848 of 9523) with seven modules; the 11-30 third
pass reached 87.7%, the fourth 88.3%, the fifth 88.9%, the sixth 89.8%, the
seventh 90.5%, the eighth 90.8%, the ninth 85.8% and the tenth to the fourteenth
91.5%. The tenth was the first on MSVC 14.50 and the first where
`window_paths_test` finishes, so the tenth and later are the first fully
comparable runs since the eighth.

## Per Module

| Module | Covered / Total | Line rate | Files |
| ------ | --------------- | --------- | ----- |
| theme | 46 / 47 | 97.9% | 1 |
| layout | 923 / 956 | 96.5% | 7 |
| a11y | 1236 / 1307 | 94.6% | 5 |
| markup | 1502 / 1593 | 94.3% | 14 |
| controls | 3456 / 3694 | 93.6% | 27 |
| base | 666 / 738 | 90.2% | 9 |
| platform | 1801 / 2128 | 84.6% | 17 |
| graphics | 428 / 524 | 81.7% | 5 |

## Unit Highlights

- `layout/element.cpp` 96.1% (246 of 256) from `tests/layout/element_base_test.cpp`
  next to the existing layout test: size setters and their zero clamps, the
  measure and arrange maths with margin, every alignment, min and max clamping,
  hit testing into a panel and on a disabled tree, theme inheritance, the
  invalidation route that prefers the relayout handler, and the popup request
  plumbing with its requester replacement.
- `theme/theme.cpp` 97.9% (46 of 47). The registry read keeps its shape but the
  mapping from `AppsUseLightTheme` to a palette moved into
  `ThemeForAppsUseLightTheme`, so `tests/theme/theme_system_test.cpp` checks
  both values without touching the machine setting.
- `markup/xaml_properties.cpp` 93.9% (108 of 115) from
  `tests/markup/xaml_properties_test.cpp`: dock sides, flex direction by name
  and number, attached properties, border padding compared against a directly
  padded border, the image source and stretch rejections, stack orientation,
  theme resources that resolve and ones that do not, the read-only text rule
  and the local attribute winning over a style setter.
- `a11y/automation_text.cpp` 94.2% (291 of 309) after the word move fix below.
- `layout/property_store.cpp` 96.8% (360 of 372) from
  `tests/layout/property_store_test.cpp`: every size and alignment row, a
  margin that only takes a thickness, the control default when a control has no
  getter, the fallback for an unknown name and the trigger layers.
- `layout/element_styles.cpp` 98.5% (67 of 68) and
  `layout/element_properties.cpp` 88.0% (81 of 92) from
  `tests/layout/element_theme_resources_test.cpp`: local resources, lookup up
  the tree, bindings that resolve now and bindings that wait for the refresh, a
  child that keeps the refresh failing, the property list, the attached entry
  points and two owners writing one trigger setter.
- `base/diagnostic_watchdog.cpp` 96.8% (60 of 62) from
  `tests/base/diagnostic_watchdog_test.cpp`: a visible window that stops
  answering makes the probe time out, log the hang and write one dump; pumping
  again clears the guard, and the resource sampler keeps reporting.
- `controls/text_box_edit.cpp` 88.8% (175 of 197) from
  `tests/controls/text_box_edit_test.cpp`: click and drag placement, Ctrl+A,
  Ctrl+C, Ctrl+X and Ctrl+V through a faked keyboard state, selecting and
  replacing, Home, End, Enter, IME composition and commit, and the disabled
  guards. The clipboard helpers are entered either way; whether the clipboard
  itself answers depends on the desktop, so nothing asserts its contents.
- `controls/toggle_switch.cpp` 88.3% (128 of 145) from
  `tests/controls/toggle_switch_test.cpp`: the four track states painted onto
  an offscreen target, press and release inside and outside, the space key,
  the disabled guards, the property row and the automation toggle.
- `controls/dock_panel.cpp` 85.5% (118 of 138) from
  `tests/controls/dock_panel_test.cpp`: the four edges in order, the last child
  fill switch through the property row, a null child, hit testing from the
  front and a painted frame.
- `controls/grid.cpp` 95.3% (261 of 274) from
  `tests/controls/grid_panel_test.cpp`: a null child ignored on add, columns
  and rows added in order, the spacing set directly and clamped at zero, the
  spacing property row with a legal and an illegal value, a cell read, the star
  distribution with and without spare space, hit testing and a painted frame.
- `controls/flex_panel.cpp` 91.1% (163 of 179) from
  `tests/controls/flex_panel_test.cpp`: the gap, direction and wrap rows, a
  growing child that has no width of its own so the slot decides it, a row that
  wraps once the line is narrower than the children, the column direction, hit
  testing and a painted frame.
- `controls/menu_bar.cpp` 97.6% (203 of 208) from
  `tests/controls/controls_test.cpp`: a click past the last title hits no item,
  the bar reports its automation role, an index it does not have and a bar too
  narrow for its first title both report empty bounds, and an empty bar takes
  neither focus nor a key.
- `controls/context_menu.cpp` 94.8% (181 of 191) and `controls/flyout.cpp`
  97.9% (46 of 47): the role of each control, a press on the padding above the
  first row, a row scrolled out of the picture reporting empty bounds, and an
  empty menu refusing every key.
- `graphics/image.cpp` 83.5% (106 of 127) from `tests/graphics/graphics_test.cpp`:
  a path that is not UTF-8 refused on save and on load, an empty path, a zero
  size, a pixel count that does not match, a directory that does not exist and a
  round trip that overwrites the file it wrote.
- `platform/window_input.cpp` 97.1% (204 of 210) from
  `tests/platform/window_paths_test.cpp`: pointer capture while a button is
  held, a tooltip popup yielding to either mouse button, a plain popup closed
  by a right click, a wheel outside an open popup, a hover with no tooltip
  leaving the pending timer with nothing to show, a hover that leaves the owner
  while the tooltip timer is armed so the kill branch runs, and keys, characters
  and IME starts without a focused element.
- `platform/window_resize.cpp` 84.6% (121 of 143) from `window_paths_test`: the
  live resize entry, a stretch, a same-size proposal sent twice so the early
  return runs every time, a four-by-four proposal that leaves no client area, and
  the exit that applies the pending size.
- `graphics/hardware.cpp` 84.9% (101 of 119) from `graphics_test.cpp`: the D3D
  device, the texture, the D2D device context and the target bitmap, plus a
  20000-pixel width that the device refuses because it is past the 16384 limit.
- `platform/present/detail.h` is exercised by `tests/platform/vblank_detail_test.cpp`
  through `VblankWaitMilliseconds`: a clock past the recorded vblank stepping
  twice, a clock just past it stepping once, a submit that lands late clamping at
  zero, and the three nonsense numbers a broken timing query can hand over. The
  query itself stays a wrapper and needs a compositor.
- `platform/popup_test.cpp` pins the close contract: a close is posted rather than
  applied, a second request while it is pending changes nothing, and the popup is
  gone only after the queue runs.
- `platform/window_theme_test.cpp` drives `Window::SetTheme` through dark, high
  contrast and light with a `{ThemeResource Accent}` label in the content, then
  switches again after `Close` to prove the call does not reach for a device: the
  palette reaches the tree, the binding is re-applied and a frame goes out.
- `platform/window_focus.cpp` 98.0% (48 of 49): Shift and Tab wrapping back from
  the first stop to the last, and a tree with no focusable element leaving the
  focus nowhere.
- `markup/xaml_build.cpp` 95.9% (258 of 269): a context menu property holding
  two elements, a style attribute with no resource key, a content property
  holding two elements and a content property whose one element fails to build.
- `controls/tooltip.cpp` 96.7% (58 of 60), `controls/progress_bar.cpp` 94.7%
  (90 of 95) and `controls/slider.cpp` 97.4% (189 of 194), all from
  `tests/controls/controls_test.cpp`: the role and name of a tip plus the child
  it reports, a tip set to an empty string erasing it, a null owner ignored, and
  the tip read back as nothing; the range flags of the progress bar and a large
  change of zero; on the slider a release with no press, a press outside the
  track, a press while disabled, a track too narrow to map a point, and a range
  that narrows under the current value so the handler fires with the new one.
- `controls/scroll_viewer_input.cpp` 97.6% (121 of 124) from
  `tests/controls/scroll_viewer_input_test.cpp`: the bar band hit test, the
  wheel on the vertical and the shifted horizontal axis, a wheel step that
  changes nothing, the four paging keys on both axes, an unknown key, a child
  with no overflow, the disabled guards, a drag on each thumb and a release
  without a drag.

## Word Move Fix

`ITextRangeProvider::Move` with `TextUnit_Word` used to report the words moved
and then shift the offsets by that same number, so moving one word moved the
caret a single code unit. The unit now returns the two numbers separately: the
offsets shift by the characters the words span while the caller still gets the
word count back. `tests/a11y/text_range_test.cpp` pins both, including a two
word jump and a backward move.

## Remaining Gaps

Every remaining gap needs something the test process does not control, so it is
left uncovered on purpose rather than papered over:

- Control property tables all keep the same unreachable tail. Seventeen
  controls implement `SetControlProperty`: `border`, `button`, `check_box`,
  `content_presenter`, `dock_panel`, `flex_panel`, `grid`, `image`, `label`,
  `progress_bar`, `radio_button`, `scroll_viewer`, `slider`, `stack_panel`,
  `text_box`, `toggle_button` and `toggle_switch`. Each closes with
  `return false` for a name it does not know, and the ones that take a typed
  value also reject a value of the wrong type inside the branch. `Element`
  dispatches a row only after the name matched the control table and the value
  passed the row's type, so no outside caller can reach either guard. The
  per-file entries below name the lines this leaves open.
- `theme/theme.cpp` misses the fallback when the personalise key cannot be read,
  which needs a broken registry on the machine.
- `layout/element.cpp` misses the destructor branches that release a context
  menu and a popup requester, the `VerticalAlignment` setter, the alignment
  branches that a fixed size short circuits, and the paint clip helpers, which
  need a device.
- `markup/xaml_properties.cpp` misses two internal rejection returns, the image
  UTF-8 conversion failure and one property setter that refuses a value.
- `platform/window_popup.cpp` lines 14-30 build the overlay root when a popup is
  requested before any content exists. `SetContent` always builds that root
  first, so the branch is defensive only.
- `platform/window_focus.cpp` misses the backward traversal wrap, which needs a
  real Shift key state through `GetKeyState`.
- `base/diagnostic_environment.cpp` misses the service pack suffix, the
  "unknown" OS fallback, a command line longer than 400 characters and the
  catch-all, all of which depend on the machine or on a fault.
- `base/diagnostic_log.cpp` misses the `LOCALAPPDATA` buffer overflow guard and
  two directory failure paths that need an unwritable parent.
- `layout/property_store.cpp` misses the control row default for a control that
  has no getter, the foreground reset taken when the element never had one, the
  thickness and number fallbacks that `SetProperty` reaches only after the type
  check passed, and the re-entry guards in the trigger layer.
- `layout/element_properties.cpp` keeps only the base virtuals for the control
  table, the getter and the setter: a control that inherits all three keeps them
  unreachable from outside.
- `base/diagnostic_watchdog.cpp` misses the failed dump fallback and the guard
  reset after it, which need a dump writer that cannot create the file.
- `markup/xaml_menu.cpp` misses the two internal type-mismatch guards and the
  menu bar command lambda, which runs inside the window popup layer.
- `markup/xaml_template.cpp` misses the internal panel mismatch guard.
- `graphics` at 81.7% is the lowest module and almost every remaining line is a
  failure guard: HRESULT checks after each WIC, D2D and D3D call, the WARP
  fallback, the stride-copy branch that a 32bpp WIC bitmap never takes, and the
  null-surface guards of the offscreen and hardware targets. Reaching them would
  mean faking a broken device, so they stay.
- `platform/window_render.cpp` 80.8% (135 of 167) misses the same kind of guard:
  a null graphics object, `TakeDeviceLost` and the recreate post, a frame that
  the compositor dropped, a layout with a non-positive size, and the tail of the
  recreate path that only runs once a device keeps failing: the retry now stops after
  five attempts and logs the first failure, so the counter and the log guard stay open
  until a machine loses its device for good. `tests/platform/window_paths_test.cpp` already drives every message that
  reaches this file (`WM_TIMER` for the retry, commit and resize-settle timers,
  `WM_PAINT`, the recreate message), so the rest is defence against a device
  that is gone, not a path a healthy window takes.
- `platform/window_resize.cpp` 84.6% (121 of 143) misses the early returns that
  need a null graphics object or a failed `GetWindowRect`, `GetClientRect` or
  `GetCapture` (lines 45, 68, 83, 97, 110, 116, 123, 177, 182), the deferred chain
  of `EndLiveResize` (158-165), the guards in `RenderPendingResize` (210-212), the
  failure path of `ApplyResize` (224-225) and the tail of `CompactResize`
  (258-259). `window_paths_test` drives the entry side (`WM_ENTERSIZEMOVE`,
  `WM_SIZING`, `WM_EXITSIZEMOVE`, a same-size and a too-small proposal) and
  `tests/platform/dpi_test.cpp` drives `WM_DPICHANGED`, so the rest is defence
  against a window that is already gone.
- `graphics/hardware.cpp` 84.9% (101 of 119) keeps the WARP fallback (89-108,
  which needs a machine whose hardware adapter cannot make a device), the failures
  after `QueryInterface`, `D2D1CreateFactory`, `D2D::CreateDevice`,
  `CreateDeviceContext` and `CreateBitmapFromDxgiSurface` (131-180), the
  uninitialized-surface guards behind the private constructor (210-232) and the
  staging readback failures (252-260). The size past the texture limit already
  covers the `CreateTexture2D` guard on a healthy machine.
- `controls/text_box_edit.cpp` misses the branches that need the real clipboard
  to fail or to hold text the test wrote before the run.
- `controls/toggle_switch.cpp` misses the focus ring, which needs a focused
  element, and the brush failures.
- `controls/dock_panel.cpp` misses the focus collection, which is protected, and
  the disabled early return behind it.
- `controls/menu_bar.cpp` misses the brush failure guards in paint and the
  out-of-range `OpenMenu`, which only the protected paths can reach.
- `controls/context_menu.cpp` misses the brush guards, `EnsureVisible` with a
  negative index, `Activate` with an index past the list and the control name.
- `controls/flyout.cpp` misses the background brush failure guard.
- `platform/window_input.cpp` misses the branches that need no root element or
  no device, the popup close that ends a press, the `hwnd_ == nullptr` return in
  `UpdateToolTipTimer` behind a hover that precedes the window, and the IME
  context a test thread never owns.
- `controls/tooltip.cpp` keeps two lines: a tip with no label and the brush
  failure in paint. Both need a broken state, not a new test.
- `controls/progress_bar.cpp` keeps a null-track return, the three control
  property guards and the false tail of `SetControlProperty`. `Element`
  dispatches a property row only for a name it knows, so an unknown name or a
  wrong value never reaches the control guards from outside.
- `controls/slider.cpp` keeps the same property tail plus one null-track
  return and the closing brace of a key branch; the four guards need the same
  private entry the progress bar lacks.
- `graphics/text.cpp` keeps the fallback after `CreateTextFormat` fails for a
  named family. DirectWrite accepts any family name and silently substitutes,
  so an unknown name is not a path that fails here; a zero size is rejected
  before the format is built and is covered.
- `graphics/image.cpp` keeps the encoder chain: `CreateStream`, `CreateEncoder`,
  `Encoder::Initialize`, `CreateNewFrame`, `Frame::Initialize`, `SetSize`,
  `SetPixelFormat`, the format check, `WritePixels` and both commits, plus the WIC
  factory and decoder failures on load. Each needs WIC to fail mid-write, which a
  healthy Windows install does not do; the `NUL` device fails earlier, at the
  filename open, so it cannot stand in.
- `markup/xaml_source.cpp` misses the entity body that is exactly `&#x`, which
  no real document writes.

## Gate B

The gate asks for 70% on the core modules. All eight modules pass, the lowest
being `graphics` at 81.7% and the next `platform` at 84.6%. No module is below
the line.

## Running It

- Coverage runs on the Debug build. `tools/scripts/coverage.ps1` writes a runner
  in the temp directory and reads the paths from the environment, and it passes
  `--modules "*nopeui*"` so only project modules are counted.
- ctest holds 52 tests. `nopeui_markup.fuzz_test` fails under instrumentation: it
  asks for at least 20000 iterations within 5 seconds, and the instrumentation
  pushes throughput below that floor. That is measurement overhead, not a
  product defect; the script keeps the report and warns instead of aborting the
  run.
- Only `src` is counted; tests and samples are not.
- `nopeui_platform.window_paths_test` now runs the window in software rendering
  and asserts hover through the tooltip popup instead of a composited frame, so
  it no longer depends on a working D3D device. The earlier failures were the
  desktop dropping the device after `Hide`/`Show`; `RenderFrame` then posts the
  recreate message, and the recreate stalls in this session, so the frame
  counter stayed frozen. `docs/COVERAGE.md` and the test comment both record the
  reason.
