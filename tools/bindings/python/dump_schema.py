"""Dump the property schema the C ABI reflects, as JSON.

Usage:
    python dump_schema.py <path to nopeui_c.dll> [output.json]

A binding generator reads this instead of hard-coding control and property
names: every entry comes from the same property tables the runtime uses, so it
cannot drift from the binary.
"""

import ctypes
import json
import sys


class Str(ctypes.Structure):
    _fields_ = [("data", ctypes.POINTER(ctypes.c_uint16)),
                ("size", ctypes.c_size_t)]


def load(dll_path):
    library = ctypes.CDLL(dll_path)
    library.nopeui_init.argtypes = [ctypes.c_void_p]
    library.nopeui_init.restype = ctypes.c_int
    library.nopeui_shutdown.argtypes = []
    library.nopeui_shutdown.restype = None
    library.nopeui_schema_json.argtypes = [ctypes.POINTER(Str)]
    library.nopeui_schema_json.restype = ctypes.c_int
    library.nopeui_str_free.argtypes = [ctypes.POINTER(Str)]
    library.nopeui_str_free.restype = None
    return library


def schema_of(library):
    text = Str()
    result = library.nopeui_schema_json(ctypes.byref(text))
    if result != 0:
        raise RuntimeError(f"nopeui_schema_json failed with {result}")
    try:
        return ctypes.string_at(text.data, text.size * 2).decode("utf-16-le")
    finally:
        library.nopeui_str_free(ctypes.byref(text))


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    library = load(argv[1])
    if library.nopeui_init(None) != 0:
        print("nopeui_init failed")
        return 1
    try:
        data = json.loads(schema_of(library))
    finally:
        library.nopeui_shutdown()

    text = json.dumps(data, indent=2, ensure_ascii=False)
    if len(argv) > 2:
        with open(argv[2], "w", encoding="utf-8", newline="\n") as handle:
            handle.write(text + "\n")
    else:
        print(text)

    print(f"{len(data['types'])} types, "
          f"{sum(len(t['properties']) for t in data['types'])} properties")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
