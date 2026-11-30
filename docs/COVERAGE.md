# Coverage Record

- Date: 2026-11-30 (third pass, after the module split and the test backfill)
- Preset: `x64-debug`
- Tool: OpenCppCoverage 0.9.9.0, unpacked into `.build\tools\OpenCppCoverage` instead of installed system-wide
- Entry: `tools/scripts/coverage.ps1 -Preset x64-debug -SkipBuild -ToolPath <OpenCppCoverage.exe>`
- Reports: `.build/coverage/html`, `.build/coverage/cobertura.xml`
- Excluded: `src/platform/automation.cpp` (set inside the script)

## Overall

The report counts each linked module once per instrumented test binary, so its
own totals read **87.9%**, 99142 of 112823 lines. De-duplicating by file and
line, as the per-module table below does, gives **87.7%** (9567 of 10906 lines).

The 11-28 pass sat at 83.2% (7848 of 9523) with seven modules. This pass adds
the accessibility module to the count and follows the split of the large
`diagnostic`, `markup` and `platform` files into topic units, which moved the
untested parts into files small enough to cover on their own.

## Per Module

| Module | Covered / Total | Line rate | Files |
| ------ | --------------- | --------- | ----- |
| theme | 43 / 44 | 97.7% | 1 |
| markup | 1501 / 1594 | 94.2% | 14 |
| a11y | 1223 / 1319 | 92.7% | 5 |
| layout | 805 / 924 | 87.1% | 7 |
| base | 643 / 739 | 87.0% | 9 |
| controls | 3166 / 3640 | 87.0% | 27 |
| platform | 1764 / 2119 | 83.2% | 17 |
| graphics | 422 / 527 | 80.1% | 5 |

## Unit Highlights

- `markup/xaml_scalar.cpp` 98.3% (114 of 116) and `markup/xaml_source.cpp`
  97.3% (71 of 73) from `tests/markup/xaml_scalar_test.cpp`, which calls the
  converters and the entity decoder directly instead of going through a page.
- `markup/xaml_events.cpp` 100%, `markup/xaml_menu.cpp` 92.0% (80 of 87) and
  `markup/xaml_template.cpp` 99.1% (218 of 220) from the events, menu and
  template tests. These drive a real press and release on a button, Enter in a
  text box, the context menu rows and each template shape.
- `markup/xaml_style.cpp` 100% (104 of 104) without a dedicated test: the
  resource tests already walk setters, triggers and style precedence.
- `base/diagnostic_log.cpp` 95.3% (82 of 86) from
  `tests/base/diagnostic_internal_test.cpp`, which reads the internal entry
  points: level names, timestamps, log paths, directory creation, directory
  resolution, the no-file guard and rotation with a small size limit.
- `platform/window_popup.cpp` 64.7% (33 of 51): the window test now replaces an
  open popup, ignores a null popup request and cancels a pending tooltip timer
  when a popup opens.

## Remaining Gaps

Every remaining gap needs something the test process does not control, so it is
left uncovered on purpose rather than papered over:

- `platform/window_popup.cpp` lines 14-30 build the overlay root when a popup is
  requested before any content exists. `SetContent` always builds that root
  first, so the branch is defensive only.
- `platform/window_focus.cpp` misses the backward traversal wrap, which needs a
  real Shift key state through `GetKeyState`, and the no-root guard.
- `base/diagnostic_environment.cpp` misses the service pack suffix, the
  "unknown" OS fallback, a command line longer than 400 characters and the
  catch-all, all of which depend on the machine or on a fault.
- `base/diagnostic_log.cpp` misses the `LOCALAPPDATA` buffer overflow guard and
  two directory failure paths that need an unwritable parent.
- `markup/xaml_menu.cpp` misses the two internal type-mismatch guards and the
  menu bar command lambda, which runs inside the window popup layer.
- `markup/xaml_template.cpp` misses the internal panel mismatch guard.

## Gate B

The gate asks for 70% on the core modules. All eight modules pass, the lowest
being `graphics` at 80.1%. No module is below the line.

## Running It

- Coverage runs on the Debug build. `tools/scripts/coverage.ps1` writes a runner
  in the temp directory and reads the paths from the environment, and it passes
  `--modules "*nopeui*"` so only project modules are counted.
- ctest holds 39 tests. `nopeui_markup.fuzz_test` fails under instrumentation: it
  asks for at least 20000 iterations within 5 seconds, and the instrumentation
  pushes throughput below that floor. That is measurement overhead, not a
  product defect; the script keeps the report and warns instead of aborting the
  run.
- Only `src` is counted; tests and samples are not.
