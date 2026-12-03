#ifndef NOPEUI_C_PLATFORM_H_
#define NOPEUI_C_PLATFORM_H_

/*
 * NopeUI platform backend ABI.
 *
 * This is the lower boundary of the library. The engine above it is pure C++
 * and knows nothing about Win32, Cocoa or X11; a backend below it owns windows,
 * the message loop, text shaping, input and accessibility. The two sides only
 * meet here.
 *
 * Unlike the public ABI in <nopeui_c/nopeui.h>, this header is not frozen
 * across releases: a backend ships with the engine and is built from the same
 * source tree. Fields may still be appended, and the `size` field is still the
 * first member, because a backend may be loaded as a separate module.
 *
 * Direction of calls
 *
 *   engine -> backend   through the `nopeui_platform` struct, passed to
 *                       `nopeui_init` or attached at runtime
 *   backend -> engine   through the `nopeui_host` struct handed over at attach
 *                       time; input, timers, dpi changes and accessibility
 *                       actions all arrive this way
 *
 * All calls into either side happen on the UI thread unless the function says
 * otherwise. The backend never links against the engine and the engine never
 * links against a backend.
 */

#include "nopeui.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------
 * Capabilities
 * ---------------------------------------------------------------------- */

#define NOPEUI_CAP_SURFACE 0x00000001u
#define NOPEUI_CAP_INPUT 0x00000002u
#define NOPEUI_CAP_TEXT 0x00000004u
#define NOPEUI_CAP_ACCESSIBILITY 0x00000008u
#define NOPEUI_CAP_SHELL 0x00000010u
#define NOPEUI_CAP_DECORATION 0x00000020u
#define NOPEUI_CAP_CLIPBOARD 0x00000040u
#define NOPEUI_CAP_DRAG_DROP 0x00000080u
#define NOPEUI_CAP_IME 0x00000100u
#define NOPEUI_CAP_TRAY 0x00000200u
#define NOPEUI_CAP_NOTIFICATION 0x00000400u
/* Surfaces live off the desktop: the engine may create and paint one before the
 * window is shown, and never waits on a compositor to do it. */
#define NOPEUI_CAP_HEADLESS_SURFACE 0x00000800u

/* -------------------------------------------------------------------------
 * Surfaces
 * ---------------------------------------------------------------------- */

typedef struct nopeui_surface_s* nopeui_surface;

/* Opaque list of draw commands produced by the engine. Defined by the
 * graphics layer; a backend only consumes it. */
typedef struct nopeui_draw_list nopeui_draw_list;

typedef struct nopeui_surface_desc {
  uint32_t size;
  void* native_parent; /* HWND, NSView, xcb_window_t, ... NULL for offscreen */
  uint32_t flags;      /* NOPEUI_SURFACE_* */
  double scale;        /* device pixels per DIP, 0 asks the backend */
  double width;        /* DIPs, 0 follows the parent */
  double height;
  /* Window caption when the backend owns a native window; borrowed. */
  nopeui_str title;
} nopeui_surface_desc;

#define NOPEUI_SURFACE_DESC_INIT \
  { sizeof(nopeui_surface_desc), NULL, 0, 0.0, 0.0, 0.0, { NULL, 0 } }

#define NOPEUI_SURFACE_OFFSCREEN 0x01u /* no window, render to a buffer */
#define NOPEUI_SURFACE_TRANSPARENT 0x02u

typedef struct nopeui_frame {
  uint32_t size;
  uint64_t frame_id;
  double timestamp; /* seconds since `nopeui_init` */
  double scale;
} nopeui_frame;

#define NOPEUI_FRAME_INIT { sizeof(nopeui_frame), 0, 0.0, 1.0 }

/* What the engine dispatched to the tree, reported to a backend that owns the
 * presentation. Same payload for both kinds; unused fields stay zero. */
typedef struct nopeui_engine_event {
  uint32_t size;
  int32_t kind;      /* NOPEUI_ENGINE_EVENT_INPUT or _ACCESSIBILITY */
  int32_t input;     /* nopeui_input_kind when kind is input */
  double timestamp;  /* 0 asks the backend to stamp it */
  double x;          /* client DIPs */
  double y;
  double wheel;
  int32_t key;
  nopeui_node element; /* the element UIA acted on, when kind is accessibility */
  int32_t action;
} nopeui_engine_event;

#define NOPEUI_ENGINE_EVENT_INIT \
  { sizeof(nopeui_engine_event), 0, 0, 0.0, 0.0, 0.0, 0.0, 0, NULL, 0 }

#define NOPEUI_ENGINE_EVENT_INPUT 0
#define NOPEUI_ENGINE_EVENT_ACCESSIBILITY 1

typedef void (*nopeui_engine_event_fn)(void* user,
                                       const nopeui_engine_event* event);

typedef struct nopeui_platform_surface {
  uint32_t size;
  nopeui_result (*create)(void* backend, const nopeui_surface_desc* desc,
                          nopeui_surface* surface);
  void (*destroy)(void* backend, nopeui_surface surface);
  nopeui_result (*resize)(void* backend, nopeui_surface surface, double width,
                          double height, double scale);
  /* Blocks or returns NOPEUI_ERROR_STATE when the backend is not ready. */
  nopeui_result (*present)(void* backend, nopeui_surface surface,
                           const nopeui_draw_list* list,
                           const nopeui_frame* frame);
  /* Copies the current surface into `pixels`, BGRA premultiplied, top down.
   * Required only for NOPEUI_SURFACE_OFFSCREEN. */
  nopeui_result (*read_pixels)(void* backend, nopeui_surface surface,
                               uint8_t* pixels, size_t stride, uint32_t width,
                               uint32_t height);
  /* Hands the tree and an event sink to a backend that presents the surface
   * itself, which is how a native host window is driven. Returning
   * NOPEUI_ERROR_NOT_SUPPORTED leaves painting to the engine. */
  nopeui_result (*attach)(void* backend, nopeui_surface surface,
                          nopeui_node content, nopeui_engine_event_fn sink,
                          void* sink_user);
  /* Dismisses the popup layer the surface is showing, if it has one. Optional:
   * a headless backend leaves it null and the engine dismisses its own layer. */
  nopeui_result (*close_popup)(void* backend, nopeui_surface surface);
  /* Native window handle for shell integration, or null. Optional. */
  void* (*native_handle)(void* backend, nopeui_surface surface);
} nopeui_platform_surface;

/* -------------------------------------------------------------------------
 * Input
 * ---------------------------------------------------------------------- */

typedef enum nopeui_input_kind {
  NOPEUI_INPUT_POINTER_MOVE = 0,
  NOPEUI_INPUT_POINTER_DOWN = 1,
  NOPEUI_INPUT_POINTER_UP = 2,
  NOPEUI_INPUT_POINTER_EXIT = 3,
  NOPEUI_INPUT_WHEEL = 4,
  NOPEUI_INPUT_KEY_DOWN = 5,
  NOPEUI_INPUT_KEY_UP = 6,
  NOPEUI_INPUT_TEXT = 7,       /* committed characters */
  NOPEUI_INPUT_COMPOSE = 8,    /* IME preedit, replace the previous one */
  NOPEUI_INPUT_COMPOSE_END = 9,
  NOPEUI_INPUT_FOCUS_GAINED = 10,
  NOPEUI_INPUT_FOCUS_LOST = 11
} nopeui_input_kind;

typedef struct nopeui_input_event {
  uint32_t size;
  nopeui_input_kind kind;
  nopeui_surface surface;
  double timestamp;
  double x; /* pointer position in DIPs */
  double y;
  double wheel;
  int32_t key;       /* platform independent key code */
  int32_t modifiers; /* NOPEUI_MODIFIER_* */
  int32_t repeat;
  nopeui_str text; /* UTF-16, borrowed */
} nopeui_input_event;

#define NOPEUI_INPUT_EVENT_INIT                                    \
  {                                                                \
    sizeof(nopeui_input_event), NOPEUI_INPUT_POINTER_MOVE, NULL,   \
        0.0, 0.0, 0.0, 0.0, 0, 0, 0, { NULL, 0 }                   \
  }

typedef struct nopeui_platform_input {
  uint32_t size;
  /* Moves keyboard focus / capture. NULL when the platform has no concept. */
  nopeui_result (*set_focus)(void* backend, nopeui_surface surface);
  nopeui_result (*set_cursor)(void* backend, nopeui_surface surface,
                              int32_t cursor);
  /* Asks the backend to deliver pointer events outside the surface while a
   * capture is active. */
  nopeui_result (*set_capture)(void* backend, nopeui_surface surface,
                               int32_t captured);
  /* Tells the backend where the text caret is, so IME candidate windows land
   * in the right place. Rectangle is in DIPs relative to the surface. */
  nopeui_result (*set_caret_rect)(void* backend, nopeui_surface surface,
                                  double x, double y, double width,
                                  double height);
} nopeui_platform_input;

/* Cursor identifiers, mapped by the backend. */
#define NOPEUI_CURSOR_ARROW 0
#define NOPEUI_CURSOR_IBEAM 1
#define NOPEUI_CURSOR_HAND 2
#define NOPEUI_CURSOR_SIZE_NS 3
#define NOPEUI_CURSOR_SIZE_WE 4
#define NOPEUI_CURSOR_SIZE_NWSE 5
#define NOPEUI_CURSOR_SIZE_NESW 6
#define NOPEUI_CURSOR_MOVE 7
#define NOPEUI_CURSOR_WAIT 8

/* -------------------------------------------------------------------------
 * Text
 * ---------------------------------------------------------------------- */

/* Opaque shaped text owned by the backend. */
typedef struct nopeui_text_run_s* nopeui_text_run;

typedef struct nopeui_font_desc {
  uint32_t size;
  nopeui_str family;
  double size_dip; /* em size in DIPs */
  int32_t weight;  /* 400 regular, 600 semibold, 700 bold */
  int32_t italic;
} nopeui_font_desc;

#define NOPEUI_FONT_DESC_INIT \
  { sizeof(nopeui_font_desc), { NULL, 0 }, 14.0, 400, 0 }

typedef struct nopeui_text_metrics {
  uint32_t size;
  double width;
  double height;
  double ascent;
  double descent;
  double line_gap;
  uint32_t glyph_count;
} nopeui_text_metrics;

#define NOPEUI_TEXT_METRICS_INIT { sizeof(nopeui_text_metrics), 0, 0, 0, 0, 0, 0 }

typedef struct nopeui_platform_text {
  uint32_t size;
  /* Measures without shaping into runs. Layout calls this on every measure
   * pass, so it must not allocate per call if it can be avoided. */
  nopeui_result (*measure)(void* backend, const nopeui_font_desc* font,
                           nopeui_str text, double max_width,
                           nopeui_text_metrics* metrics);
  /* Shapes for painting. The run is owned by the backend until released. */
  nopeui_result (*shape)(void* backend, const nopeui_font_desc* font,
                         nopeui_str text, nopeui_text_run* run);
  void (*release_run)(void* backend, nopeui_text_run run);
  /* Resolves the font actually used for a character, following the platform
   * fallback chain. Fills `family` with a borrowed string. */
  nopeui_result (*fallback)(void* backend, const nopeui_font_desc* font,
                            uint32_t codepoint, nopeui_str* family);
  /* Paints a shaped run. `target` is the frame's render target, owned by the
   * engine and valid only for the call; on Windows it is an ID2D1RenderTarget*
   * the backend may query for Direct2D. `x` and `y` are the top-left corner of
   * the run in DIPs, `color` is 0xAARRGGBB. Appended after ABI 0.1, so check
   * `size` before calling: a backend built against an older header leaves it
   * unread and the engine falls back to its own run. */
  nopeui_result (*draw)(void* backend, nopeui_text_run run, void* target,
                        double x, double y, uint32_t color);
} nopeui_platform_text;

/* -------------------------------------------------------------------------
 * Accessibility
 * ---------------------------------------------------------------------- */

#define NOPEUI_A11Y_BUTTON 1
#define NOPEUI_A11Y_EDIT 2
#define NOPEUI_A11Y_TEXT 3
#define NOPEUI_A11Y_LIST 4
#define NOPEUI_A11Y_LIST_ITEM 5
#define NOPEUI_A11Y_DIALOG 6
#define NOPEUI_A11Y_MENU 7
#define NOPEUI_A11Y_MENU_ITEM 8
#define NOPEUI_A11Y_SLIDER 9
#define NOPEUI_A11Y_SCROLL 10
#define NOPEUI_A11Y_GROUP 11

#define NOPEUI_A11Y_STATE_FOCUSED 0x01u
#define NOPEUI_A11Y_STATE_ENABLED 0x02u
#define NOPEUI_A11Y_STATE_CHECKED 0x04u
#define NOPEUI_A11Y_STATE_EXPANDED 0x08u
#define NOPEUI_A11Y_STATE_SELECTED 0x10u

/* Node ids are stable for the lifetime of the tree, unique per process. */
typedef struct nopeui_platform_a11y {
  uint32_t size;
  nopeui_result (*create_node)(void* backend, uint64_t id, uint64_t parent,
                               int32_t role, nopeui_str name);
  nopeui_result (*destroy_node)(void* backend, uint64_t id);
  nopeui_result (*set_name)(void* backend, uint64_t id, nopeui_str name);
  nopeui_result (*set_state)(void* backend, uint64_t id, uint32_t state);
  /* Bounds in DIPs relative to the surface. */
  nopeui_result (*set_bounds)(void* backend, uint64_t id, nopeui_surface surface,
                              double x, double y, double width, double height);
  nopeui_result (*notify_focus)(void* backend, uint64_t id);
  /* Raised by the backend when the assistive tool invokes a default action. */
  nopeui_result (*on_invoke)(void* backend, uint64_t id,
                             void (*callback)(void* engine, uint64_t id),
                             void* engine);
} nopeui_platform_a11y;

/* -------------------------------------------------------------------------
 * Shell services
 * ---------------------------------------------------------------------- */

typedef struct nopeui_file_filter {
  uint32_t size;
  nopeui_str label;
  nopeui_str pattern; /* "*.png;*.jpg" */
} nopeui_file_filter;

typedef struct nopeui_file_dialog_desc {
  uint32_t size;
  nopeui_str title;
  nopeui_str initial_path;
  const nopeui_file_filter* filters;
  uint32_t filter_count;
  int32_t allow_multiple;
  int32_t pick_directory;
} nopeui_file_dialog_desc;

typedef struct nopeui_platform_shell {
  uint32_t size;
  /* Blocking modal pick. Returns NOPEUI_ERROR_STATE when the user cancels;
   * `selected` is copied into library owned memory, freed with
   * `nopeui_str_free`. */
  nopeui_result (*open_file)(void* backend, const nopeui_file_dialog_desc* desc,
                             nopeui_str* selected, uint32_t* count);
  nopeui_result (*save_file)(void* backend, const nopeui_file_dialog_desc* desc,
                             nopeui_str* selected);
  nopeui_result (*show_message)(void* backend, nopeui_str title,
                                nopeui_str message, int32_t kind);
  nopeui_result (*open_url)(void* backend, nopeui_str url);
  nopeui_result (*clipboard_get_text)(void* backend, nopeui_str* text);
  nopeui_result (*clipboard_set_text)(void* backend, nopeui_str text);
  nopeui_result (*show_notification)(void* backend, nopeui_str title,
                                     nopeui_str body);
} nopeui_platform_shell;

/* -------------------------------------------------------------------------
 * Window decoration
 * ---------------------------------------------------------------------- */

#define NOPEUI_HITTEST_CLIENT 0
#define NOPEUI_HITTEST_CAPTION 1
#define NOPEUI_HITTEST_MINIMIZE 2
#define NOPEUI_HITTEST_MAXIMIZE 3
#define NOPEUI_HITTEST_CLOSE 4
#define NOPEUI_HITTEST_RESIZE_LEFT 5
#define NOPEUI_HITTEST_RESIZE_RIGHT 6
#define NOPEUI_HITTEST_RESIZE_TOP 7
#define NOPEUI_HITTEST_RESIZE_BOTTOM 8

typedef struct nopeui_monitor_info {
  uint32_t size;
  double x;
  double y;
  double width;  /* DIPs */
  double height;
  double scale;
  int32_t primary;
  int32_t work_x; /* work area, DIPs */
  int32_t work_y;
  int32_t work_width;
  int32_t work_height;
} nopeui_monitor_info;

typedef struct nopeui_platform_window {
  uint32_t size;
  /* Custom captions: the engine reports which part of the client area the
   * pointer is over, the backend turns it into resize/move/snap behaviour. */
  nopeui_result (*hit_test)(void* backend, nopeui_surface surface, double x,
                            double y, int32_t* result);
  nopeui_result (*set_maximized)(void* backend, nopeui_surface surface,
                                 int32_t maximized);
  nopeui_result (*set_fullscreen)(void* backend, nopeui_surface surface,
                                  int32_t fullscreen);
  nopeui_result (*monitors)(void* backend, nopeui_monitor_info* monitors,
                            uint32_t* count);
  /* Shows the system snap layout flyout at the given caption button. */
  nopeui_result (*show_snap_layouts)(void* backend, nopeui_surface surface,
                                     double x, double y);
} nopeui_platform_window;

/* -------------------------------------------------------------------------
 * Loop and timing
 * ---------------------------------------------------------------------- */

typedef struct nopeui_platform_loop {
  uint32_t size;
  /* Runs the platform message loop until `nopeui_quit` or the last surface
   * closes. Must pump host callbacks. */
  nopeui_result (*run)(void* backend);
  /* Wakes the loop after `nopeui_post` queued work. */
  nopeui_result (*wake)(void* backend);
  /* Called by the engine when a frame is needed; the backend schedules a
   * present at the next vsync. */
  nopeui_result (*request_frame)(void* backend, nopeui_surface surface);
  double (*refresh_rate)(void* backend, nopeui_surface surface);
} nopeui_platform_loop;

/* -------------------------------------------------------------------------
 * Packets
 * ---------------------------------------------------------------------- */

typedef struct nopeui_platform {
  uint32_t size;      /* sizeof(nopeui_platform) as the backend compiled it */
  uint32_t version;   /* NOPEUI_C_ABI_MAJOR/MINOR packed, see below */
  uint32_t capabilities;
  const char* name;   /* "win32", "cocoa", "x11", "offscreen" */
  void* backend;      /* backend private state, passed back into every call */

  const nopeui_platform_surface* surface;
  const nopeui_platform_input* input;
  const nopeui_platform_text* text;
  const nopeui_platform_a11y* accessibility;
  const nopeui_platform_shell* shell;
  const nopeui_platform_window* window;
  const nopeui_platform_loop* loop;
} nopeui_platform;

#define NOPEUI_PLATFORM_VERSION ((NOPEUI_C_ABI_MAJOR << 16) | NOPEUI_C_ABI_MINOR)

/* -------------------------------------------------------------------------
 * Host callbacks
 *
 * The engine implements these; the backend calls them. Everything here must be
 * safe to call from the UI thread only, except `wake`, which any thread may
 * call.
 * ---------------------------------------------------------------------- */

typedef struct nopeui_host {
  uint32_t size;
  void* engine;

  /* Input and lifecycle. */
  void (*input)(void* engine, const nopeui_input_event* event);
  void (*surface_created)(void* engine, nopeui_surface surface);
  void (*surface_resized)(void* engine, nopeui_surface surface, double width,
                          double height, double scale);
  void (*surface_destroyed)(void* engine, nopeui_surface surface);
  void (*close_requested)(void* engine, nopeui_surface surface);

  /* Asks the engine to produce and present one frame. */
  void (*render)(void* engine, nopeui_surface surface, const nopeui_frame* frame);

  /* Accessibility action from the platform, addressed by node id. */
  void (*a11y_invoke)(void* engine, uint64_t id);

  /* Drag and drop, when NOPEUI_CAP_DRAG_DROP is set. */
  void (*drop_files)(void* engine, nopeui_surface surface, const nopeui_str* paths,
                     uint32_t count, double x, double y);
} nopeui_host;

/* Called by the host application before `nopeui_init` when it wants to supply
 * its own backend. The structs must outlive the library. */
NOPEUI_API nopeui_result nopeui_platform_set(const nopeui_platform* platform,
                                             const nopeui_host* host);

/* Returns the backend currently in use, or NULL after shutdown. */
NOPEUI_API const nopeui_platform* nopeui_platform_current(void);

/* Built-in backend by name: "offscreen" renders into a buffer, "win32" hosts a
 * real window with its own input and popup layer. NULL when unknown. */
NOPEUI_API const nopeui_platform* nopeui_platform_builtin(nopeui_str name);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* NOPEUI_C_PLATFORM_H_ */
