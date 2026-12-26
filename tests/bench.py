"""Real folders: every mode against 7z -mx9. Only reads the folders; writes archives to tests/work."""
import os,subprocess,sys,time
here=os.path.dirname(os.path.abspath(__file__)); w=os.path.join(here,"work"); os.makedirs(w,exist_ok=True); src=sys.argv[1]; modes=sys.argv[2].split(","); nm=os.path.basename(src.rstrip("/\\")); extra=sys.argv[3:]
def run(c,**k): t=time.time(); p=subprocess.run(c,capture_output=True,text=True,encoding="utf8",errors="replace",**k); return p,time.time()-t
z=os.path.join(w,nm+".7z"); 
if os.path.exists(z): os.remove(z)
p,t=run(["7z","a","-bso0","-bsp0","-mx=9",z,src]); s7=os.path.getsize(z); print(f"{nm}: 7z -mx9 {s7:,} bytes {t:.0f}s",flush=True)
for m in modes:
    a=os.path.join(w,nm+"-"+m+".ansh"); p,t=run([os.path.join(here,"..","build","brine.exe"),"pack",src,a,"--"+m,"--overwrite"]+extra); 
    if p.returncode not in(0,1): print(m,p.returncode,p.stderr); continue
    s=os.path.getsize(a); q,u=run([os.path.join(here,"..","build","brine.exe"),"test",a]+extra); print(f"  {m:7s}{s:>12,} bytes  {100*(s/s7-1):+.1f}% vs 7z | pack {t:.0f}s, test {u:.0f}s exit {q.returncode} | {p.stderr.strip().splitlines()[0]}",flush=True)
