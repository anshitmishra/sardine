"""Old-style videos: packed on Windows, unpacked on Linux and the other way round, in every mode.

  python tests/films.py <folder with small MP4 files> [modes]      needs WSL and build/brine

The videos come from FFmpeg, for example:  ffmpeg -f lavfi -i testsrc2=s=176x144:d=2 -c:v libx264 -profile:v baseline a.mp4"""
import glob
import hashlib
import os
import random
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
work = os.path.join(HERE, "work", "films%d" % random.randrange(99999))
src = os.path.join(work, "in")
os.makedirs(src)
EXE = os.path.join(HERE, "..", "build", "brine.exe")
picks = sorted((f for f in glob.glob(os.path.join(sys.argv[1], "*.m*")) if os.path.getsize(f) < 2_000_000), key=os.path.getsize)
for f in picks:
    shutil.copy2(f, src)
data = open(picks[0], "rb").read()
r = random.Random(3)
broken = bytearray(data)
for _ in range(20):
    broken[r.randrange(len(broken))] ^= 1 << r.randrange(8)
made = {"copy.mp4": data, "cut.mp4": data[: len(data) // 2], "broken.mp4": bytes(broken), "tail.mp4": data + b"something after the film" * 50, "empty.mp4": b"", "text.txt": b"some ordinary text\n" * 200}
for name, d in made.items():
    open(os.path.join(src, name), "wb").write(d)
open(os.path.join(work, "l.sh"), "w", newline="\n").write('cd "$(dirname "$0")"; ../../../build/brine "$@"\n')


def tree(d):
    return sorted((os.path.relpath(os.path.join(p, f), d).replace("\\", "/"), hashlib.sha1(open(os.path.join(p, f), "rb").read()).hexdigest()) for p, _, F in os.walk(d) for f in F)


def windows(*a):
    return subprocess.run([EXE, *a], cwd=work, capture_output=True)


def linux(*a):
    return subprocess.run(["wsl", "-d", "Ubuntu", "--", "bash", "l.sh", *a], cwd=work, capture_output=True, stdin=subprocess.DEVNULL)


want, bad = tree(src), 0
size = sum(os.path.getsize(os.path.join(src, f)) for f in os.listdir(src))
print(len(want), "files,", f"{size:,} bytes")
for mode in (sys.argv[2] if len(sys.argv) > 2 else "fast,normal,best").split(","):
    for name, a, b in (("Windows to Linux", windows, linux), ("Linux to Windows", linux, windows)):
        t, ar, out = time.time(), f"{name[0]}{mode}.ansh", f"{name[0]}{mode}"
        p, q = a("pack", "in", ar, "--" + mode), b("unpack", ar, out)
        ok = p.returncode == 0 and q.returncode == 0 and tree(os.path.join(work, out, "in")) == want
        bad += not ok
        print(f"  {mode:6s} {name}: {'exact' if ok else 'WRONG ' + (p.stderr + q.stderr).decode(errors='replace')[-300:]}, {os.path.getsize(os.path.join(work, ar)) if os.path.exists(os.path.join(work, ar)) else 0:,} bytes, {time.time() - t:.0f} s", flush=True)
one = windows("unpack", "Wfast.ansh", "one", "--only", "copy.mp4")
bad += one.returncode != 0 or open(os.path.join(work, "one", "in", "copy.mp4"), "rb").read() != data
print("problems", bad)
