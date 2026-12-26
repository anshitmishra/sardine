"""The channel between app and engine, passwords, picking and pausing."""
import os,subprocess,hashlib,shutil,time,random,sys
h=os.path.dirname(os.path.abspath(__file__)); w=os.path.join(h,"work","channel%d"%random.randrange(99999)); s=os.path.join(w,"Box"); os.makedirs(os.path.join(s,"a","deep")); os.makedirs(os.path.join(s,"none")); E=os.path.join(h,"..","build","brine.exe")
for i,f in enumerate(("core.h","eng.h","batch.h","main.cpp")): shutil.copy2(os.path.join(h,"..","engine","src",f),os.path.join(s,("","a","a/deep","a")[i],f))
open(os.path.join(s,"a","naïve ü अ.txt"),"w",encoding="utf8").write("hello\n"*50)
def tree(d): return sorted((os.path.relpath(os.path.join(p,f),d).replace("\\","/"),hashlib.sha1(open(os.path.join(p,f),"rb").read()).hexdigest()) for p,_,F in os.walk(d) for f in F)
def ui(args,first=(),act=None,exe=None):
    p=subprocess.Popen((exe or [E])+args+["--ui"],cwd=w,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL); p.stdin.write(("".join(x+"\n" for x in first)+"start\n").encode()); p.stdin.flush(); L=[]
    if act: act(p,L)
    for l in p.stdout: L.append(l.decode("utf8").rstrip("\n").split("\t"))
    return p.wait(),[x for x in L if x[0].startswith("@")]
bad=0
def ck(n,ok):
    global bad; print("  %-5s %s"%("ok" if ok else "FAIL",n)); bad+=not ok
def kind(L,k): return [x for x in L if x[0]=="@"+k]
c,L=ui(["pack","Box","p.ansh","--fast"]); ck("pack, with progress",c==0 and kind(L,"packed") and kind(L,"progress")); c,L=ui(["list","p.ansh"]); names=[x[4] for x in L if x[0]=="@e"]; ck("list with other alphabets",c==0 and "Box/a/naïve ü अ.txt" in names and "Box/none" in names and kind(L,"listed")[0][4]=="0")
P="pâss wörd ✓"; c,L=ui(["pack","Box","s.ansh","--fast","--password"],["password\t"+P]); raw=open(os.path.join(w,"s.ansh"),"rb").read(); ck("protected pack",c==0 and raw[:4]==b"GNMX"); ck("nothing readable inside",b"GNMA" not in raw and b"Box" not in raw)
c,L=ui(["list","s.ansh"]); ck("asks for the password",kind(L,"error")[0][1]=="password"); c,L=ui(["list","s.ansh"],["password\tpass word"]); ck("wrong password refused",kind(L,"error")[0][1]=="password" and not kind(L,"e")); c,L=ui(["list","s.ansh"],["password\t"+P]); ck("right password lists, marked protected",c==0 and kind(L,"listed")[0][4]=="1")
c,L=ui(["unpack","s.ansh","o1"],["password\t"+P]); ck("protected unpack exact",c==0 and tree(os.path.join(w,"o1","Box"))==tree(s))
c,L=ui(["unpack","p.ansh","o2"],["pick\tBox/a/deep","strip\tBox/a"]); ck("pick a folder, without its parents",c==0 and [x[0] for x in tree(os.path.join(w,"o2"))]==["deep/batch.h"]); c,L=ui(["unpack","p.ansh","o3"],["pick\tBox/core.h","pick\tBox/a/naïve ü अ.txt"]); ck("pick two files",c==0 and len(tree(os.path.join(w,"o3")))==2); c,L=ui(["unpack","p.ansh","o4"],["pick\tBox/nothere"]); ck("pick something missing",c==3 and not os.path.exists(os.path.join(w,"o4")))
c,L=ui(["test","s.ansh"],["password\t"+P]); ck("test protected",c==0 and kind(L,"tested"))
# tampering, cutting, reordering: every change must be refused
r=random.Random(5); ok=0; n=0; t0=time.time(); big=os.urandom(200000); open(os.path.join(w,"r.bin"),"wb").write(big); ui(["pack","r.bin","r.ansh","--fast","--password"],["password\tx"]); R=open(os.path.join(w,"r.ansh"),"rb").read()
while time.time()-t0<25:
    g=bytearray(R); k=n%5
    if k==0: g=g[:r.randrange(40,len(g))]
    elif k==1: g=g[:32+65552*r.randrange(1,3)]
    elif k==2: g[32:32+65552],g[32+65552:32+131104]=g[32+65552:32+131104],g[32:32+65552]
    elif k==3: g+=os.urandom(r.randrange(1,99))
    else: g[r.randrange(len(g))]^=1<<r.randrange(8)
    open(os.path.join(w,"x.ansh"),"wb").write(g); c,L=ui(["test","x.ansh"],["password\tx"]); n+=1; ok+=c==3
ck("%d damaged protected archives, %d refused"%(n,ok),ok==n)
def stop(p,L): time.sleep(1.5); p.stdin.write(b"stop\n"); p.stdin.flush()
c,L=ui(["pack","Box","z.ansh","--best"],act=stop); ck("stop",c==130 and not [f for f in os.listdir(w) if f.startswith("z.")])
def vanish(p,L): time.sleep(1); p.stdin.close()
c,L=ui(["pack","Box","z.ansh","--best"],act=vanish); ck("app disappears: work stops, nothing left",c==130 and not [f for f in os.listdir(w) if f.startswith("z.")])
def pause(p,L):
    time.sleep(1.2); p.stdin.write(b"pause\n"); p.stdin.flush(); time.sleep(.5); import threading; got=[]
    t=threading.Thread(target=lambda:[got.append((time.time(),l)) for l in iter(p.stdout.readline,b"")]); t.start(); time.sleep(2); v={l.split(b"\t")[1] for q,l in got[-8:] if l.startswith(b"@progress")}; L.append(["@paused",str(len(v))]); p.stdin.write(b"go\n"); p.stdin.flush(); p.wait(); t.join(); L.extend(l.decode("utf8").rstrip("\n").split("\t") for q,l in got)
c,L=ui(["pack","Box","n.ansh","--normal"],act=pause); ck("pause stands still, then finishes",c==0 and kind(L,"paused")[0][1]=="1" and bool(kind(L,"packed")))
wsl=["wsl","-d","Ubuntu","--","bash","-c",'../../../build/brine "$@"',"x"]; open(os.path.join(w,"l.sh"),"w",newline="\n").write('../../../build/brine "$@"\n'); lin=["wsl","-d","Ubuntu","--","bash","l.sh"]
c,L=ui(["unpack","s.ansh","lo"],["password\t"+P],exe=lin); ck("protected: Windows to Linux",c==0 and tree(os.path.join(w,"lo","Box"))==tree(s)); c,L=ui(["pack","Box","l.ansh","--fast","--password"],["password\t"+P],exe=lin); c2,L=ui(["unpack","l.ansh","wo"],["password\t"+P]); ck("protected: Linux to Windows",c==0 and c2==0 and tree(os.path.join(w,"wo","Box"))==tree(s))
q=subprocess.run([E,"test","s.ansh","--password"],cwd=w,input=(P+"\n").encode(),capture_output=True); ck("password on the command line tool",q.returncode==0); print("problems",bad)
