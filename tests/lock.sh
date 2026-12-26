cd "$(dirname "$0")/.." && mkdir -p tests/work; g++ -O2 -g -fsanitize=address,undefined -mavx2 -std=c++20 -w tests/lock.cpp -o tests/work/lock && ./tests/work/lock; python3 - <<'P'
import hashlib,subprocess,os
for i in range(6):
    p,s="pw%d-%s"%(i,os.urandom(4+i*9).hex()),os.urandom(8).hex(); a=subprocess.check_output(["./tests/work/lock",p,s,str(10+i),str(1+i%3)]).decode().strip(); b=hashlib.scrypt(p.encode(),salt=s.encode(),n=1<<(10+i),r=8,p=1+i%3,maxmem=1<<28,dklen=32).hex(); print("  against Python's scrypt","ok" if a==b else "FAIL")
P
