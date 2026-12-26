"""Archives made on Windows must unpack on Linux and the other way round, in every mode."""
import os,subprocess,hashlib,shutil,sys,time
here=os.path.dirname(os.path.abspath(__file__)); w=os.path.join(here,"work","cross"); s=os.path.join(w,"in"); os.makedirs(os.path.join(s,"sub"),exist_ok=True)
G="C:/Program Files/Git/"; src=[os.path.join(here,"..","engine","src",f) for f in("core.h","batch.h","themes.h")]+[G+"mingw64/share/git/git-for-windows.ico",G+"usr/bin/basename.exe",G+"usr/bin/uname.exe",G+"mingw64/share/git-gui/lib/git-gui.ico","C:/Windows/System32/OpenSSH/ssh-add.exe"]
import glob
src+=glob.glob("C:/Program Files/**/*.png",recursive=True)[:4] if len(sys.argv)<2 or sys.argv[1]!="nopng" else []; n=0
for f in src:
    if os.path.isfile(f) and os.path.getsize(f)<300000: shutil.copy2(f,os.path.join(s,"sub",f"{n}_"+os.path.basename(f))); n+=1
import gzip; open(os.path.join(s,"t.gz"),"wb").write(gzip.compress(open(src[0],"rb").read(),6,mtime=0))
def tree(d):
    d='\\\\?\\'+os.path.abspath(d)
    return sorted((os.path.relpath(os.path.join(p,f),d).replace("\\","/"),hashlib.sha1(open(os.path.join(p,f),"rb").read()).hexdigest(),int(os.path.getmtime(os.path.join(p,f)))) for p,_,F in os.walk(d) for f in F)
want=tree(s); print(len(want),"files",sum(os.path.getsize(os.path.join(p,f)) for p,_,F in os.walk(s) for f in F),"bytes"); win=[os.path.join(here,"..","build","brine.exe")]; open(os.path.join(w,"l.sh"),"w",newline="\n").write('cd "$(dirname "$0")"; ../../../build/brine "$@"\n'); rel=os.path.relpath(os.path.join(w,"l.sh"),w)
def W(*a): return subprocess.run(win+list(a),cwd=w,capture_output=True,text=True,encoding="utf8")
def L(*a): return subprocess.run(["wsl","-d","Ubuntu","--","bash","l.sh"]+list(a),cwd=w,capture_output=True,text=True,encoding="utf8",stdin=subprocess.DEVNULL)
bad=0; k=str(int(time.time()))
import shutil
s2=os.path.join(w,"in2"); os.makedirs(s2,exist_ok=True)
for f in src[:3]+src[4:5]: shutil.copy2(f,s2)
open(os.path.join(s2,"e.dat"),"wb").close()
for m in(sys.argv[2].split(",") if len(sys.argv)>2 else ("fast","normal","best")):
    d="in2" if m=="best" else "in"; want=tree(os.path.join(w,d))
    for a,b,n1,n2 in((W,L,"Windows","Linux"),(L,W,"Linux","Windows")):
        t=time.time(); ar=f"{n1}-{m}.ansh"; p=a("pack",d,ar,"--"+m,"--overwrite"); o=f"out-{n1}-{m}-{k}"; q=b("unpack",ar,o); ok=p.returncode==0 and q.returncode==0 and tree(os.path.join(w,o,d))==want; bad+=not ok; print(f"  {m:6s} {n1} -> {n2}: {'exact' if ok else 'WRONG '+p.stderr[-200:]+q.stderr[-200:]}  {os.path.getsize(os.path.join(w,ar)) if os.path.exists(os.path.join(w,ar)) else 0:,} bytes  {time.time()-t:.0f}s",flush=True)
print("problems",bad)
