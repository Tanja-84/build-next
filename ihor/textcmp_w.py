
import sys; sys.path.insert(0,'/home/user/build-next/ihor/tools')
from mdpy import *
import json, hashlib
NM={'L':LEFT,'R':RIGHT,'U':UP,'D':DOWN,'S':START,'C':CC,'A':A,'B':B}
for scr,arg,ks in json.loads(sys.argv[1]):
    K={int(k.split(':')[1]):NM[k.split(':')[0]] for k in ks.split()}; m=MD(); hold=0; key=0
    for _ in range(16): m.w16('dbg_boot',scr); m.w16('dbg_arg',arg); m.frame(1)
    H=set()
    for f in range(330):
        if f in K: key=K[f]; hold=4
        m.frame(1,key if hold else 0); hold=max(0,hold-1)
        if f>=290: H.add(hashlib.md5(m.fb()[64:].tobytes()).hexdigest())
    print(json.dumps(sorted(H)),flush=True)
