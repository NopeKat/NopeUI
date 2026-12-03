#ifndef NOPEUI_C_NOPEUI_H_
#define NOPEUI_C_NOPEUI_H_

/*
 * NopeUI public C ABI.
 *
 * This header is the only surface the library exposes to other languages.
 * Everything here is plain C99: no C++ types, no namespaces, no templates, no
 * exceptions. Bindings for C#, Rust, Python, Go and the like are generated or
 * hand written against this file alone.
 *
 * Conventions
 *
 *  - Every public struct starts with a `size` field holding `sizeof` of the
 *    struct as the caller compiled it. Call `nopeui_*_init` first, then fill
 *    in fields. A newer library reads only what fits. Fields are never
 *    inserted or reordered, only appended.
 *  - Handles are opaque pointers. A node borrowed from a tree is owned by the
 *    tree: do not release it. Call `nopeui_node_retain` when the handle has to
 *    outlive the tree, and `nopeui_node_release` when done.
 *  - Strings are UTF-16 code units, not bytes, and never NUL terminated. They
 *    are borrowed for the duration of the call unless stated otherwise. Convert
 *    from UTF-8 at the edge of the binding, not inside the library.
 *  - Callbacks run on the UI thread. Mutating the tree from a callback is
 *    allowed except during layout and paint; use `nopeui_post` from any other
 *    thread instead of calling directly.
 *  - Functions return `nopeui_result`. No error is ever reported by throwing
 *    across the boundary. Details for the last failure on the calling thread
 *    come from `nopeui_last_error`.
 */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------
 * Version and export
 * ---------------------------------------------------------------------- */

#define NOPEUI_C_ABI_MAJOR 0
#define NOPEUI_C_ABI_MINOR 1

#if defined(_WIN32) && defined(NOPEUI_C_BUILD_DLL)
#define NOPEUI_API __declspec(dllexport)
#elif defined(_WIN32) && defined(NOPEUI_C_USE_DLL)
#define NOPEUI_API __declspec(dllimport)
#else
#define NOPEUI_API
#endif

/* Packing is the default for every struct here. A binding that changes packing
 * silently breaks every size check, so do not. */

/* -------------------------------------------------------------------------
 * Results
 * ---------------------------------------------------------------------- */

typedef enum nopeui_result {
  NOPEUI_OK = 0,
  NOPEUI_ERROR_INVALID_ARGUMENT = 1,
  NOPEUI_ERROR_OUT_OF_MEMORY = 2,
  NOPEUI_ERROR_NOT_FOUND = 3,
  NOPEUI_ERROR_WRONG_THREAD = 4,
  NOPEUI_ERROR_NOT_SUPPORTED = 5,
  NOPEUI_ERROR_STATE = 6,
  NOPEUI_ERROR_INTERNAL = 7
} nopeui_result;

/* UTF-8 message owned by the library, valid until the next failing call on the
 * same thread. Never freed by the caller. */
NOPEUI_API const char* nopeui_last_error(void);

/* ABI numbers the loaded library was built with. */
NOPEUI_API void nopeui_abi_version(int32_t* major, int32_t* minor);

/* -------------------------------------------------------------------------
 * Strings
 * ---------------------------------------------------------------------- */

/* A UTF-16 code unit. C++ spells it `char16_t`, C spells it `uint16_t`; both
 * have the same layout, and naming it here keeps UTF-16 literals assignable
 * from either language without a cast. */
#ifdef __cplusplus
typedef char16_t nopeui_char16;
#else
typedef uint16_t nopeui_char16;
#endif

typedef struct nopeui_str {
  const nopeui_char16* data; /* may be NULL when size is 0 */
  size_t size;               /* number of code units, terminator excluded */
} nopeui_str;

/* Builds a view over a NUL terminated UTF-16 literal. */
NOPEUI_API nopeui_str nopeui_str_from_utf16(const nopeui_char16* text);

/* Copies `text` into a library owned buffer. The copy lives until
 * `nopeui_str_free`. Use only for values that must outlive the call. */
NOPEUI_API nopeui_result nopeui_str_copy(nopeui_str source, nopeui_str* copy);
NOPEUI_API void nopeui_str_free(nopeui_str* value);

/* Every node type with its property table as one JSON document, for binding
 * generators. Release the result with `nopeui_str_free`. */
NOPEUI_API nopeui_result nopeui_schema_json(nopeui_str* json);

/* -------------------------------------------------------------------------
 * Handles
 * ---------------------------------------------------------------------- */

typedef struct nopeui_window_s* nopeui_window;
typedef struct nopeui_node_s* nopeui_node;

typedef nopeui_node nopeui_button;
typedef nopeui_node nopeui_toggle_button;
typedef nopeui_node nopeui_text_box;
typedef nopeui_node nopeui_combo_box;
typedef nopeui_node nopeui_list_box;
typedef nopeui_node nopeui_content_dialog;
typedef nopeui_node nopeui_flyout;
typedef nopeui_node nopeui_menu_flyout;
typedef nopeui_node nopeui_tooltip;
typedef nopeui_node nopeui_scroll_viewer;
typedef nopeui_node nopeui_slider;
typedef nopeui_node nopeui_progress_bar;

/* -------------------------------------------------------------------------
 * Values
 * ---------------------------------------------------------------------- */

typedef enum nopeui_value_kind {
  NOPEUI_VALUE_NULL = 0,
  NOPEUI_VALUE_NUMBER = 1,  /* double, DIPs or unitless */
  NOPEUI_VALUE_INTEGER = 2, /* int64 */
  NOPEUI_VALUE_BOOLEAN = 3, /* int32, 0 or 1 */
  NOPEUI_VALUE_TEXT = 4,    /* nopeui_str */
  NOPEUI_VALUE_COLOR = 5,   /* uint32, 0xAARRGGBB */
  NOPEUI_VALUE_OBJECT = 6,  /* handle, borrowed */
  NOPEUI_VALUE_THICKNESS = 7 /* four DIP edges */
} nopeui_value_kind;

typedef struct nopeui_value {
  nopeui_value_kind kind;
  union {
    double number;
    int64_t integer;
    int32_t boolean;
    nopeui_str text;
    uint32_t color;
    void* object;
    struct {
      double left;
      double top;
      double right;
      double bottom;
    } thickness;
  } as;
} nopeui_value;

/* One property write. `name` is a property name from the C++ property table,
 * spelled exactly as there: "Width", "Height", "Margin", "Text", "FontSize",
 * "IsChecked". Names are matched case sensitively. */
typedef struct nopeui_prop {
  nopeui_str name;
  nopeui_value value;
} nopeui_prop;

/* -------------------------------------------------------------------------
 * Events
 * ---------------------------------------------------------------------- */

typedef enum nopeui_event_kind {
  NOPEUI_EVENT_CLICK = 0,
  NOPEUI_EVENT_POINTER_DOWN = 1,
  NOPEUI_EVENT_POINTER_UP = 2,
  NOPEUI_EVENT_POINTER_MOVE = 3,
  NOPEUI_EVENT_POINTER_EXIT = 4,
  NOPEUI_EVENT_WHEEL = 5,
  NOPEUI_EVENT_KEY_DOWN = 6,
  NOPEUI_EVENT_KEY_UP = 7,
  NOPEUI_EVENT_TEXT_INPUT = 8,
  NOPEUI_EVENT_VALUE_CHANGED = 9,
  NOPEUI_EVENT_SELECTION_CHANGED = 10,
  NOPEUI_EVENT_CLOSE_REQUESTED = 11
} nopeui_event_kind;

typedef struct nopeui_event {
  uint32_t size;
  nopeui_event_kind kind;
  nopeui_node target; /* borrowed, valid for the duration of the callback */
  double timestamp;   /* seconds since `nopeui_init` */
  double x;           /* pointer position, DIPs */
  double y;
  double wheel;       /* wheel delta in lines, positive away from the user */
  int32_t key;        /* virtual key code */
  int32_t modifiers;  /* NOPEUI_MODIFIER_* bit set */
  nopeui_str text;    /* text input, borrowed */
} nopeui_event;

#define NOPEUI_MODIFIER_SHIFT 0x01
#define NOPEUI_MODIFIER_CONTROL 0x02
#define NOPEUI_MODIFIER_ALT 0x04
#define NOPEUI_MODIFIER_WINDOWS 0x08

/* Runs on the UI thread. Return value is reserved; return 0. */
typedef int32_t (*nopeui_event_fn)(void* user, const nopeui_event* event);

/* Runs on the UI thread at the start of the next frame. */
typedef void (*nopeui_task_fn)(void* user);

/* -------------------------------------------------------------------------
 * Lifetime
 * ---------------------------------------------------------------------- */

typedef struct nopeui_init_desc {
  uint32_t size;
  const struct nopeui_platform* platform; /* NULL selects the built-in backend */
  nopeui_str application_name;            /* optional, for diagnostics */
} nopeui_init_desc;

#define NOPEUI_INIT_DESC_INIT \
  { sizeof(nopeui_init_desc), NULL, { NULL, 0 } }

/* Starts the library. Call once per process, on the thread that will run the
 * message loop. */
NOPEUI_API nopeui_result nopeui_init(const nopeui_init_desc* desc);
NOPEUI_API void nopeui_shutdown(void);

/* Posts work to the UI thread. Safe from any thread. */
NOPEUI_API nopeui_result nopeui_post(nopeui_task_fn task, void* user);

/* -------------------------------------------------------------------------
 * Window
 * ---------------------------------------------------------------------- */

typedef struct nopeui_window_desc {
  uint32_t size;
  nopeui_str title;
  double width;  /* DIPs */
  double height; /* DIPs */
  double min_width;
  double min_height;
  int32_t resizable;
} nopeui_window_desc;

#define NOPEUI_WINDOW_DESC_INIT                                        \
  {                                                                    \
    sizeof(nopeui_window_desc), { NULL, 0 }, 800.0, 600.0, 0.0, 0.0, 1 \
  }

NOPEUI_API nopeui_result nopeui_window_create(const nopeui_window_desc* desc,
                                              nopeui_window* window);

/* The root content of the window. The window owns it. */
NOPEUI_API nopeui_result nopeui_window_set_content(nopeui_window window,
                                                   nopeui_node content);
NOPEUI_API nopeui_node nopeui_window_content(nopeui_window window);

NOPEUI_API nopeui_result nopeui_window_show(nopeui_window window);
NOPEUI_API nopeui_result nopeui_window_set_title(nopeui_window window,
                                                 nopeui_str title);
NOPEUI_API nopeui_result nopeui_window_invalidate(nopeui_window window);
NOPEUI_API nopeui_result nopeui_window_close(nopeui_window window);

/* Lays the content out and writes one frame to a PNG file. The offscreen
 * backend has no screen, so this is how its output is inspected; a windowed
 * backend may implement it as a screenshot. */
NOPEUI_API nopeui_result nopeui_window_render_png(nopeui_window window,
                                                  nopeui_str path);

/* Runs the message loop until the last window closes or `nopeui_quit`. */
NOPEUI_API nopeui_result nopeui_window_run(nopeui_window window);
NOPEUI_API void nopeui_quit(void);

/* Dismisses the anchored popup layer a window may be showing. Popups belong to
 * the window, not to the flyout, because only a hosted surface can take input
 * and decide that a click landed outside. */
NOPEUI_API nopeui_result nopeui_window_close_popup(nopeui_window window);

/* Native window handle when the backend owns one, NULL otherwise. Escape hatch
 * for shell integration; the ABI does not depend on it. */
NOPEUI_API void* nopeui_window_native(nopeui_window window);

NOPEUI_API nopeui_result nopeui_window_on_close(nopeui_window window,
                                                nopeui_event_fn callback,
                                                void* user);

/* Observes the input a hosted window dispatches. `kind` uses the
 * `nopeui_input_kind` values from `nopeui_c/platform.h`, coordinates are client
 * DIPs, and an offscreen window never reports because nothing drives it. */
typedef void (*nopeui_input_fn)(nopeui_window window, int32_t kind, double x,
                                double y, int32_t key, double wheel, void* user);
NOPEUI_API nopeui_result nopeui_window_on_input(nopeui_window window,
                                                nopeui_input_fn callback,
                                                void* user);

/* Accessibility actions a platform can perform on an element. */
typedef enum nopeui_accessible_action {
  NOPEUI_ACCESSIBLE_INVOKE = 0,
  NOPEUI_ACCESSIBLE_TOGGLE = 1,
  NOPEUI_ACCESSIBLE_SELECT = 2,
  NOPEUI_ACCESSIBLE_SET_TEXT = 3,
  NOPEUI_ACCESSIBLE_SET_RANGE = 4,
  NOPEUI_ACCESSIBLE_SCROLL = 5
} nopeui_accessible_action;

/* Observes those actions after the engine applied them, so a host can mirror
 * assistive input. `element` is borrowed and valid only during the call. */
typedef void (*nopeui_accessible_fn)(nopeui_window window, nopeui_node element,
                                     int32_t action, void* user);
NOPEUI_API nopeui_result nopeui_window_on_accessible(nopeui_window window,
                                                     nopeui_accessible_fn callback,
                                                     void* user);

/* -------------------------------------------------------------------------
 * Nodes
 * ---------------------------------------------------------------------- */

/* Creates a node of the given type name, for example "button", "text_box",
 * "grid", "fluid_grid". Type names match the C++ control names in lower snake
 * case with the `nopeui` namespace dropped. The typed helpers below are thin
 * wrappers over this function and exist only for discoverability. */
NOPEUI_API nopeui_result nopeui_node_create(nopeui_str type_name,
                                            nopeui_node* node);

/* Borrowed handles are owned by their tree. Retain before the tree goes away. */
NOPEUI_API nopeui_node nopeui_node_retain(nopeui_node node);
NOPEUI_API void nopeui_node_release(nopeui_node node);

/* Appends a child. The parent takes ownership of the handle. */
NOPEUI_API nopeui_result nopeui_node_append_child(nopeui_node parent,
                                                  nopeui_node child);
NOPEUI_API nopeui_result nopeui_node_insert_child(nopeui_node parent,
                                                  uint32_t index,
                                                  nopeui_node child);
NOPEUI_API nopeui_result nopeui_node_remove_child(nopeui_node parent,
                                                  nopeui_node child);
NOPEUI_API nopeui_result nopeui_node_clear_children(nopeui_node node);
NOPEUI_API uint32_t nopeui_node_child_count(nopeui_node node);
NOPEUI_API nopeui_node nopeui_node_child(nopeui_node node, uint32_t index);

/* Writes several properties in one cross-boundary call. Preferred over one
 * call per property: every call is cheap but not free. */
NOPEUI_API nopeui_result nopeui_node_apply(nopeui_node node,
                                           const nopeui_prop* props,
                                           uint32_t count);

NOPEUI_API nopeui_result nopeui_node_set_str(nopeui_node node,
                                            nopeui_str name,
                                            nopeui_str value);
NOPEUI_API nopeui_result nopeui_node_set_number(nopeui_node node,
                                                nopeui_str name, double value);
NOPEUI_API nopeui_result nopeui_node_set_bool(nopeui_node node, nopeui_str name,
                                              int32_t value);

/* Color is 0xAARRGGBB. The engine keeps the RGB channels; alpha is currently
 * ignored by the theme brushes. */
NOPEUI_API nopeui_result nopeui_node_set_color(nopeui_node node, nopeui_str name,
                                               uint32_t argb);
NOPEUI_API nopeui_result nopeui_node_set_thickness(nopeui_node node,
                                                   nopeui_str name, double left,
                                                   double top, double right,
                                                   double bottom);

NOPEUI_API nopeui_result nopeui_node_get_str(nopeui_node node, nopeui_str name,
                                             nopeui_str* value);
NOPEUI_API nopeui_result nopeui_node_get_number(nopeui_node node,
                                                nopeui_str name, double* value);
NOPEUI_API nopeui_result nopeui_node_get_bool(nopeui_node node, nopeui_str name,
                                              int32_t* value);
NOPEUI_API nopeui_result nopeui_node_get_color(nopeui_node node, nopeui_str name,
                                               uint32_t* argb);
NOPEUI_API nopeui_result nopeui_node_get_thickness(nopeui_node node,
                                                   nopeui_str name, double* left,
                                                   double* top, double* right,
                                                   double* bottom);

NOPEUI_API nopeui_result nopeui_node_focus(nopeui_node node);
NOPEUI_API nopeui_result nopeui_node_invalidate(nopeui_node node);

/* Subscribes one handler per event kind. Passing NULL removes it. */
NOPEUI_API nopeui_result nopeui_node_on(nopeui_node node,
                                        nopeui_event_kind kind,
                                        nopeui_event_fn callback, void* user);

/* -------------------------------------------------------------------------
 * Controls
 *
 * Only controls with behaviour of their own get entry points. Layout
 * containers (grid, stack_panel, flex_panel, canvas, dock_panel, border,
 * adaptive_panel, fluid_grid, virtualizing_panel) are created with
 * `nopeui_node_create` and configured with properties.
 * ---------------------------------------------------------------------- */

NOPEUI_API nopeui_result nopeui_button_create(nopeui_button* button);
NOPEUI_API nopeui_result nopeui_button_set_text(nopeui_button button,
                                                nopeui_str text);
NOPEUI_API nopeui_result nopeui_button_on_click(nopeui_button button,
                                                nopeui_event_fn callback,
                                                void* user);

NOPEUI_API nopeui_result nopeui_toggle_button_create(
    nopeui_toggle_button* button);
NOPEUI_API nopeui_result nopeui_toggle_button_set_text(
    nopeui_toggle_button button, nopeui_str text);
NOPEUI_API nopeui_result nopeui_toggle_button_set_checked(
    nopeui_toggle_button button, int32_t checked);

NOPEUI_API nopeui_result nopeui_text_box_create(nopeui_text_box* text_box);
NOPEUI_API nopeui_result nopeui_text_box_set_text(nopeui_text_box text_box,
                                                  nopeui_str text);
NOPEUI_API nopeui_result nopeui_text_box_get_text(nopeui_text_box text_box,
                                                  nopeui_str* text);
NOPEUI_API nopeui_result nopeui_text_box_set_placeholder(
    nopeui_text_box text_box, nopeui_str text);

NOPEUI_API nopeui_result nopeui_combo_box_create(nopeui_combo_box* combo_box);
NOPEUI_API nopeui_result nopeui_combo_box_add_item(nopeui_combo_box combo_box,
                                                   nopeui_str text);
NOPEUI_API nopeui_result nopeui_combo_box_clear_items(
    nopeui_combo_box combo_box);
NOPEUI_API nopeui_result nopeui_combo_box_set_selected(
    nopeui_combo_box combo_box, int32_t index);
NOPEUI_API nopeui_result nopeui_combo_box_selected(nopeui_combo_box combo_box,
                                                   int32_t* index);

NOPEUI_API nopeui_result nopeui_list_box_create(nopeui_list_box* list_box);
NOPEUI_API nopeui_result nopeui_list_box_add_item(nopeui_list_box list_box,
                                                  nopeui_str text);
NOPEUI_API nopeui_result nopeui_list_box_clear_items(nopeui_list_box list_box);
NOPEUI_API nopeui_result nopeui_list_box_set_selected(nopeui_list_box list_box,
                                                      int32_t index);

NOPEUI_API nopeui_result nopeui_content_dialog_create(
    nopeui_window window, nopeui_content_dialog* dialog);
NOPEUI_API nopeui_result nopeui_content_dialog_set_title(
    nopeui_content_dialog dialog, nopeui_str title);
NOPEUI_API nopeui_result nopeui_content_dialog_set_message(
    nopeui_content_dialog dialog, nopeui_str message);
NOPEUI_API nopeui_result nopeui_content_dialog_add_button(
    nopeui_content_dialog dialog, nopeui_str text, nopeui_event_fn callback,
    void* user);
NOPEUI_API nopeui_result nopeui_content_dialog_show(
    nopeui_content_dialog dialog);
NOPEUI_API nopeui_result nopeui_content_dialog_close(
    nopeui_content_dialog dialog);

NOPEUI_API nopeui_result nopeui_flyout_create(nopeui_flyout* flyout);
NOPEUI_API nopeui_result nopeui_flyout_set_content(nopeui_flyout flyout,
                                                   nopeui_node content);
NOPEUI_API nopeui_result nopeui_flyout_show_at(nopeui_flyout flyout,
                                               nopeui_node anchor);
NOPEUI_API nopeui_result nopeui_flyout_close(nopeui_flyout flyout);

NOPEUI_API nopeui_result nopeui_menu_flyout_create(
    nopeui_menu_flyout* menu);
NOPEUI_API nopeui_result nopeui_menu_flyout_add_item(
    nopeui_menu_flyout menu, nopeui_str text, nopeui_event_fn callback,
    void* user);
NOPEUI_API nopeui_result nopeui_menu_flyout_add_separator(
    nopeui_menu_flyout menu);

NOPEUI_API nopeui_result nopeui_tooltip_create(nopeui_tooltip* tooltip);
NOPEUI_API nopeui_result nopeui_tooltip_set_text(nopeui_tooltip tooltip,
                                                 nopeui_str text);

NOPEUI_API nopeui_result nopeui_scroll_viewer_create(
    nopeui_scroll_viewer* viewer);
NOPEUI_API nopeui_result nopeui_scroll_viewer_set_content(
    nopeui_scroll_viewer viewer, nopeui_node content);
NOPEUI_API nopeui_result nopeui_scroll_viewer_scroll_to(
    nopeui_scroll_viewer viewer, double x, double y);

NOPEUI_API nopeui_result nopeui_slider_create(nopeui_slider* slider);
NOPEUI_API nopeui_result nopeui_slider_set_range(nopeui_slider slider,
                                                 double minimum,
                                                 double maximum);
NOPEUI_API nopeui_result nopeui_slider_set_value(nopeui_slider slider,
                                                 double value);
NOPEUI_API nopeui_result nopeui_slider_value(nopeui_slider slider,
                                             double* value);

NOPEUI_API nopeui_result nopeui_progress_bar_create(
    nopeui_progress_bar* progress_bar);
NOPEUI_API nopeui_result nopeui_progress_bar_set_value(
    nopeui_progress_bar progress_bar, double value);

/* -------------------------------------------------------------------------
 * Diagnostics
 * ---------------------------------------------------------------------- */

/* Writes the current tree, its layout boxes and property counts to a string
 * owned by the library. Intended for tests and bug reports. */
NOPEUI_API nopeui_result nopeui_node_dump(nopeui_node node, nopeui_str* dump);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* NOPEUI_C_NOPEUI_H_ */
