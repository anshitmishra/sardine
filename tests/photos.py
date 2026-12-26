"""Photos: packed on Windows, unpacked on Linux and the other way round, in every mode; also archives of format 2.

  python tests/photos.py <folder with some JPEG files> [modes]      needs WSL and build/brine"""
import glob
import hashlib
import os
import random
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
work = os.path.join(HERE, "work", "photos%d" % random.randrange(99999))
src = os.path.join(work, "in")
os.makedirs(os.path.join(src, "sub"))
EXE = os.path.join(HERE, "..", "build", "brine.exe")
found = sorted((f for f in glob.glob(os.path.join(sys.argv[1], "**", "*"), recursive=True) if f.lower().endswith((".jpg", ".jpeg"))), key=os.path.getsize)
picks = found[:: max(1, len(found) // 5)][:5]
for i, f in enumerate(picks):
    shutil.copy2(f, os.path.join(src, "sub" if i % 2 else "", f"{i}.jpg"))
data = open(picks[-1], "rb").read()
open(os.path.join(src, "copy.jpg"), "wb").write(data)
open(os.path.join(src, "cut.jpg"), "wb").write(data[: len(data) // 2])
open(os.path.join(src, "tail.jpg"), "wb").write(open(picks[0], "rb").read() + b"something after the picture" * 50)
open(os.path.join(src, "noise.bin"), "wb").write(random.Random(1).randbytes(400000))
open(os.path.join(src, "text.txt"), "w").write("some ordinary text\n" * 200)
shutil.copy(os.path.join(HERE, "..", "docs", "guide.md"), src)
open(os.path.join(work, "l.sh"), "w", newline="\n").write('cd "$(dirname "$0")"; ../../../build/brine "$@"\n')


def tree(d):
    return sorted((os.path.relpath(os.path.join(p, f), d).replace("\\", "/"), hashlib.sha1(open(os.path.join(p, f), "rb").read()).hexdigest()) for p, _, F in os.walk(d) for f in F)


def windows(*a):
    return subprocess.run([EXE, *a], cwd=work, capture_output=True)


def linux(*a):
    return subprocess.run(["wsl", "-d", "Ubuntu", "--", "bash", "l.sh", *a], cwd=work, capture_output=True, stdin=subprocess.DEVNULL)


want, bad = tree(src), 0
size = sum(os.path.getsize(os.path.join(p, f)) for p, _, F in os.walk(src) for f in F)
print(len(want), "files,", f"{size:,} bytes")
for mode in (sys.argv[2] if len(sys.argv) > 2 else "fast,normal,best").split(","):
    for name, a, b in (("Windows to Linux", windows, linux), ("Linux to Windows", linux, windows)):
        t, ar, out = time.time(), f"{name[0]}{mode}.ansh", f"{name[0]}{mode}"
        p, q = a("pack", "in", ar, "--" + mode), b("unpack", ar, out)
        ok = p.returncode == 0 and q.returncode == 0 and tree(os.path.join(work, out, "in")) == want
        bad += not ok
        print(f"  {mode:6s} {name}: {'exact' if ok else 'WRONG ' + (p.stderr + q.stderr).decode(errors='replace')[-300:]}, {os.path.getsize(os.path.join(work, ar)) if os.path.exists(os.path.join(work, ar)) else 0:,} bytes, {time.time() - t:.0f} s", flush=True)
one = windows("unpack", "Wfast.ansh", "one", "--only", "copy.jpg")
bad += one.returncode != 0 or open(os.path.join(work, "one", "in", "copy.jpg"), "rb").read() != data
print("problems", bad)
