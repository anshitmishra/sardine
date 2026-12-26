"""Collects the files that the built-in samples may be taken from, all of them free to share:

  text      the standard library and documentation text of Python (PSF licence), and Sardine's own source code
  programs  python3xx.dll (PSF licence) and sqlite3.dll (public domain), as shipped with Python for Windows

  python make_samples.py <output folder>

Then run choose_samples on the result. Files with a copyright notice of their own, e-mail addresses or private paths
are left out. The licence texts are in THIRD-PARTY-NOTICES.md."""
import glob
import os
import re
import struct
import sys
import sysconfig

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
UNWANTED = re.compile(rb"copyright|\(c\) \d{4}|licen[sc]ed? (under|to)|all rights reserved|[\w.+-]+@[\w-]+\.\w|[A-Z]:\\+Users\\", re.I)


def save(name, files):
    with open(name, "wb") as f:
        f.write(struct.pack(f"<{len(files) + 1}I", len(files), *map(len, files)))
        f.writelines(files)
    print(f"{os.path.basename(name)}: {len(files)} files, {sum(map(len, files)):,} bytes")


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    lib = sysconfig.get_paths()["stdlib"]
    text, left = [], 0
    skip = ("site-packages", "test", "idlelib", "turtledemo", "lib2to3", "__pycache__", "encodings")
    for p in sorted(glob.glob(os.path.join(lib, "**", "*.py"), recursive=True)):
        if any(x in os.path.relpath(p, lib).split(os.sep) for x in skip):
            continue
        d = open(p, "rb").read()
        if UNWANTED.search(d):
            left += 1
        else:
            text.append(d)
    print(left, "Python files with notices, addresses or paths left out")
    for pattern in ("engine/src/*.*", "app/src/*.cs", "app/setup/*.cs", "app/assets/*.xaml", "docs/[!g]*.md", "brand/*.svg"):
        text += [open(p, "rb").read() for p in sorted(glob.glob(os.path.join(ROOT, pattern)))]
    save(os.path.join(out, "text.col"), text)
    base = sys.base_prefix
    programs = glob.glob(os.path.join(base, "python3[0-9]*.dll")) + [os.path.join(base, "DLLs", "sqlite3.dll")]
    save(os.path.join(out, "programs.col"), [open(p, "rb").read() for p in programs])


if __name__ == "__main__":
    main()
