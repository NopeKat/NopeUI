"""Check that overrides hide and mark generated members.

Usage:
    python overrides_test.py

No DLL is needed: the emitter is fed a small schema so the rules stay covered
even when the real property tables grow.
"""

import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import generate_bindings  # noqa: E402

SCHEMA = json.dumps({
    "types": [{
        "name": "button",
        "properties": [
            {"name": "Width", "type": "float", "flags": ["affects_measure"]},
            {"name": "Text", "type": "string", "flags": []},
        ],
    }],
})

OVERRIDES = {
    "hide": ["button.Width"],
    "deprecated": {"button.Text": "use Label instead"},
}


def main():
    cpp = generate_bindings.emit(SCHEMA, OVERRIDES, "cpp")
    checks = [
        ("hidden property is gone", "SetWidth" not in cpp),
        ("kept property stays", "SetText" in cpp),
        ("deprecation marker", '[[deprecated("use Label instead")]]' in cpp),
    ]
    cs = generate_bindings.emit(SCHEMA, OVERRIDES, "cs")
    checks.append(("csharp obsolete marker", '[Obsolete("use Label instead")]' in cs))
    rust = generate_bindings.emit(SCHEMA, OVERRIDES, "rust")
    checks.append(("rust deprecated note", '#[deprecated(note = "use Label instead")]' in rust))

    failed = [label for label, ok in checks if not ok]
    for label in failed:
        print(f"failed: {label}")
    if failed:
        return 1
    print(f"{len(checks)} override rules hold")
    return 0


if __name__ == "__main__":
    sys.exit(main())
