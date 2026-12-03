# platform_text

A minimal C program that hands NopeUI its own text stack. It keeps the built-in
win32 surfaces and message loop, replaces only `nopeui_platform.text`, and
paints each run as an underline through the Direct2D target the engine passes to
`draw`.

Build `nopeui_platform_text_example`, then run it: the window shows one label
whose text is measured, shaped and painted by this file instead of DirectWrite.

The three calls a real stack implements:

- `measure` runs on every layout pass and must not allocate if it can be avoided.
- `shape` returns an opaque run the library owns until `release_run`.
- `draw` paints into a target that is valid only for the call; on Windows it is
  an `ID2D1RenderTarget*`, and the run's top-left corner is `(x, y)` in DIPs.
