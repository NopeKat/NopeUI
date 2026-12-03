"""Drive the nopeui C ABI from Python through ctypes.

Usage:
    python nopeui_demo.py <path to nopeui_c.dll>

The point of the demo is to prove the contract: the same header other languages
bind against is enough to build a window, put controls in it, set properties,
subscribe to a click and write a frame, without any generated glue.
"""

import ctypes
import os
import sys
import tempfile

OK = 0

# Strings handed to the library must stay alive for the duration of the call.
_keepalive = []


class Str(ctypes.Structure):
    _fields_ = [("data", ctypes.POINTER(ctypes.c_uint16)),
                ("size", ctypes.c_size_t)]


class Thickness(ctypes.Structure):
    _fields_ = [("left", ctypes.c_double),
                ("top", ctypes.c_double),
                ("right", ctypes.c_double),
                ("bottom", ctypes.c_double)]


class ValuePayload(ctypes.Union):
    _fields_ = [("number", ctypes.c_double),
                ("integer", ctypes.c_int64),
                ("boolean", ctypes.c_int32),
                ("text", Str),
                ("color", ctypes.c_uint32),
                ("object", ctypes.c_void_p),
                ("thickness", Thickness)]


class Value(ctypes.Structure):
    _fields_ = [("kind", ctypes.c_int), ("payload", ValuePayload)]


class Prop(ctypes.Structure):
    _fields_ = [("name", Str), ("value", Value)]


class WindowDesc(ctypes.Structure):
    _fields_ = [("size", ctypes.c_uint32),
                ("title", Str),
                ("width", ctypes.c_double),
                ("height", ctypes.c_double),
                ("min_width", ctypes.c_double),
                ("min_height", ctypes.c_double),
                ("resizable", ctypes.c_int32)]


class Event(ctypes.Structure):
    _fields_ = [("size", ctypes.c_uint32),
                ("kind", ctypes.c_int),
                ("target", ctypes.c_void_p),
                ("timestamp", ctypes.c_double),
                ("x", ctypes.c_double),
                ("y", ctypes.c_double),
                ("wheel", ctypes.c_double),
                ("key", ctypes.c_int32),
                ("modifiers", ctypes.c_int32),
                ("text", Str)]


EVENT_CLICK = 0
VALUE_NUMBER = 1
VALUE_TEXT = 4

EVENT_FN = ctypes.CFUNCTYPE(ctypes.c_int32, ctypes.c_void_p,
                            ctypes.POINTER(Event))


def text(value):
    """UTF-16 view of a Python string, kept alive until the process exits."""
    encoded = value.encode("utf-16-le")
    units = (ctypes.c_uint16 * max(1, len(value)))()
    if encoded:
        ctypes.memmove(units, encoded, len(encoded))
    _keepalive.append(units)
    return Str(units, len(value))


def bind(library):
    library.nopeui_init.argtypes = [ctypes.c_void_p]
    library.nopeui_init.restype = ctypes.c_int
    library.nopeui_window_create.argtypes = [ctypes.POINTER(WindowDesc),
                                             ctypes.POINTER(ctypes.c_void_p)]
    library.nopeui_window_create.restype = ctypes.c_int
    library.nopeui_node_create.argtypes = [Str, ctypes.POINTER(ctypes.c_void_p)]
    library.nopeui_node_create.restype = ctypes.c_int
    library.nopeui_node_append_child.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    library.nopeui_node_append_child.restype = ctypes.c_int
    library.nopeui_node_apply.argtypes = [ctypes.c_void_p, ctypes.POINTER(Prop),
                                          ctypes.c_uint32]
    library.nopeui_node_apply.restype = ctypes.c_int
    library.nopeui_node_child_count.argtypes = [ctypes.c_void_p]
    library.nopeui_node_child_count.restype = ctypes.c_uint32
    library.nopeui_window_set_content.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    library.nopeui_window_content.argtypes = [ctypes.c_void_p]
    library.nopeui_window_content.restype = ctypes.c_void_p
    library.nopeui_window_render_png.argtypes = [ctypes.c_void_p, Str]
    library.nopeui_window_render_png.restype = ctypes.c_int
    library.nopeui_node_dump.argtypes = [ctypes.c_void_p, ctypes.POINTER(Str)]
    library.nopeui_node_dump.restype = ctypes.c_int
    library.nopeui_window_close.argtypes = [ctypes.c_void_p]
    library.nopeui_window_close.restype = ctypes.c_int


def expect(result, message):
    if result != OK:
        raise AssertionError("%s (result %d)" % (message, result))


def main():
    if len(sys.argv) < 2:
        print("usage: nopeui_demo.py <nopeui_c.dll>")
        return 2
    library = ctypes.CDLL(os.path.abspath(sys.argv[1]))
    bind(library)
    expect(library.nopeui_init(None), "init")

    desc = WindowDesc()
    desc.size = ctypes.sizeof(WindowDesc)
    desc.title = text("Python")
    desc.width = 360.0
    desc.height = 240.0
    desc.resizable = 1
    window = ctypes.c_void_p()
    expect(library.nopeui_window_create(ctypes.byref(desc), ctypes.byref(window)),
           "window_create")

    root = ctypes.c_void_p()
    expect(library.nopeui_node_create(text("stack_panel"), ctypes.byref(root)),
           "node_create stack")

    button = ctypes.c_void_p()
    expect(library.nopeui_button_create(ctypes.byref(button)), "button_create")
    expect(library.nopeui_button_set_text(button, text("Run")), "button_set_text")

    clicks = []

    def on_click(user, event):
        clicks.append(event.contents.kind)
        return 0

    callback = EVENT_FN(on_click)
    expect(library.nopeui_button_on_click(button, callback, None), "button_on_click")

    label = ctypes.c_void_p()
    expect(library.nopeui_node_create(text("label"), ctypes.byref(label)), "label")
    expect(library.nopeui_node_set_str(label, text("Text"), text("Hello from Python")),
           "label text")

    expect(library.nopeui_node_append_child(root, button), "append button")
    expect(library.nopeui_node_append_child(root, label), "append label")
    if library.nopeui_node_child_count(root) != 2:
        raise AssertionError("child count")

    props = (Prop * 2)()
    props[0].name = text("Width")
    props[0].value.kind = VALUE_NUMBER
    props[0].value.payload.number = 180.0
    props[1].name = text("FontSize")
    props[1].value.kind = VALUE_NUMBER
    props[1].value.payload.number = 16.0
    expect(library.nopeui_node_apply(button, props, 2), "node_apply")

    expect(library.nopeui_window_set_content(window, root), "set_content")

    output = os.path.join(tempfile.gettempdir(), "nopeui_python.png")
    expect(library.nopeui_window_render_png(window, text(output)), "render_png")
    if os.path.getsize(output) == 0:
        raise AssertionError("the frame is empty")
    os.remove(output)

    dump = Str()
    expect(library.nopeui_node_dump(library.nopeui_window_content(window),
                                    ctypes.byref(dump)), "node_dump")
    tree = ctypes.string_at(dump.data, dump.size * 2).decode("utf-16-le")
    for name in ("StackPanel", "Button", "Label"):
        if name not in tree:
            raise AssertionError("dump misses %s" % name)

    expect(library.nopeui_window_close(window), "window_close")
    library.nopeui_shutdown()
    print("python binding ok: %d bytes of tree, %d click handlers armed"
          % (len(tree), 1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
