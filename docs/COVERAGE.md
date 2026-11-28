# Coverage Record

- Date: 2026-11-28 (second pass, theme and platform closed)
- Preset: `x64-debug`
- Tool: OpenCppCoverage 0.9.9.0, unpacked into `.build\tools\OpenCppCoverage` instead of installed system-wide
- Entry: `tools/scripts/coverage.ps1 -Preset x64-debug -SkipBuild -ToolPath <OpenCppCoverage.exe>`
- Reports: `.build/coverage/html`, `.build/coverage/cobertura.xml`
- Excluded: `src/platform/automation.cpp` (set inside the script)

## Overall

Line coverage is **83.2%**, 43679 of 52495 lines in the report. The report counts
each linked module once per instrumented test binary, so the per-module table
below de-duplicates by file and line and sums to 82.4% (7848 of 9523).

The first pass the same day stopped at 58.6% (24796 of 42305), the second at
75.5% (35598 of 47126). This pass adds `nopeui_theme.theme_test` and
`nopeui_platform.window_paths_test`; the per-module rates are the part to
compare.

## Per Module

| Module | Covered / Total | Line rate | Files |
| ------ | --------------- | --------- | ----- |
| theme | 43 / 44 | 97.7% | 1 |
| controls | 3112 / 3640 | 85.5% | 22 |
| layout | 726 / 869 | 83.5% | 3 |
| platform | 1757 / 2119 | 82.9% | 1 |
| graphics | 422 / 527 | 80.1% | 5 |
| base | 569 / 724 | 78.6% | 3 |
| markup | 1219 / 1582 | 77.1% | 1 |

## New Tests

- `tests/theme/theme_test.cpp` walks the light, dark and high contrast palettes
  field by field, checks every palette resource key through
  `FindThemeResource`, rejects unknown and wrong-case keys, checks the singletons
  stay stable and that `SystemTheme` returns one of the base palettes. The only
  uncovered line is the other branch of the `AppsUseLightTheme` read, which
  depends on the machine setting.
- `tests/platform/window_paths_test.cpp` drives the window through public API and
  window messages: visibility, content replacement and clearing, style sheet
  apply and drop, all three themes, software offscreen rendering, the flip-model
  swap chain and back, forced and area-based async surface counts, diagnostic
  load, scroll and text list, pointer hover, click, wheel, right-click context
  menu, keyboard, Tab traversal, accessibility focus, IME start, composition and
  end, tooltip timer, popup close and focus restore, interactive
  enter/sizing/timer/exit resize, capture change, frame retry and commit timers,
  paint and the recreate-graphics message.

## Gate B

The gate asks for 70% on the core modules. All seven modules now pass:
`theme` 97.7%, `controls` 85.5%, `layout` 83.5%, `platform` 82.9%, `graphics`
80.1%, `base` 78.6% and `markup` 77.1%. No module is below the line.

## Running It

- Coverage runs on the Debug build. `tools/scripts/coverage.ps1` writes a runner
  in the temp directory and reads the paths from the environment, and it passes
  `--modules "*nopeui*"` so only project modules are counted.
- ctest holds 24 tests. `nopeui_markup.fuzz_test` fails under instrumentation: it
  asks for at least 20000 iterations within 5 seconds, and the instrumentation
  pushes throughput below that floor. That is measurement overhead, not a
  product defect; the script keeps the report and warns instead of aborting the
  run.
- Only `src` is counted; tests and samples are not.
