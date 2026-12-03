"""Check that every symbol the public headers declare exists in the DLL.

Usage:
    python check_exports.py <path to nopeui_c.dll> <include/nopeui_c directory>

The headers are the contract a binding author reads, so a declaration without an
export is a broken promise even when nothing links it in tests yet.
"""

import ctypes
import glob
import os
import re
import sys

DECLARATION = re.compile(r"NOPEUI_API\s+[A-Za-z_][\w\s\*]*?\b(nopeui_\w+)\s*\(")


def declared(directory):
    names = []
    for path in sorted(glob.glob(os.path.join(directory, "*.h"))):
        with open(path, "r", encoding="utf-8") as handle:
            text = handle.read()
        for match in DECLARATION.finditer(text):
            names.append(match.group(1))
    # A declaration can appear once per header; the check is about coverage.
    return sorted(set(names))


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    library = ctypes.CDLL(argv[1])
    names = declared(argv[2])
    if not names:
        print("no declarations found; the header pattern changed")
        return 1
    missing = []
    for name in names:
        try:
            getattr(library, name)
        except AttributeError:
            missing.append(name)
    if missing:
        for name in missing:
            print(f"missing export: {name}")
        return 1
    print(f"{len(names)} declared exports present")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
