#!/usr/bin/env python3
"""memdiff.py EXE_A EXE_B RUN [N...]: where game memory differs between two builds of a route, at its checkpoints or
at retraces N. Run from the checkout, with a built decomp beside it for the names (DECOMP). Addresses of the executable
don't count, as in the hash; what is left is either stale stack bytes in a struct the game only partly filled, or a real
difference: look at each."""
import bisect,os,subprocess,sys,tempfile,shutil,re
C=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DECOMP=os.environ.get('DECOMP') or os.path.dirname(C)+'/pkmn-colosseum'
sys.path.insert(0,C+'/tools/regress'); import routes
a,b,run=sys.argv[1:4]; ns=[int(x) for x in sys.argv[4:]]
spec=routes.RUNS[run]; ns=ns or spec['state']
def go(exe,tag):
    d=tempfile.mkdtemp(prefix='colo-memdiff-'+tag)
    env={k:v for k,v in os.environ.items() if not k.startswith(('SMS_','COLO_'))}
    env.update({'COLO_DETERMINISTIC':'1','COLO_HD_MODELS':'0','COLO_INPUT_ONLY':'1','COLO_AUDIO':'0','SMS_HEADLESS':'1','SMS_TEXTURE_PACKS':'0','SMS_GX_SHADER_CACHE':d+'/gx.bin','XDG_DATA_HOME':d,'XDG_STATE_HOME':d,'XDG_CACHE_HOME':d,
      'COLO_STATE_HASH':','.join(map(str,ns)),'COLO_EXIT_AT':str(max(ns)+2),'COLO_STATE_DUMP':d},**{})
    env.update(spec.get('env',{}))
    subprocess.run(['setarch','x86_64','-R',exe,C+'/rom/GC6E01.iso'],cwd=C,env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=300)
    return d
A,B=go(a,'a'),go(b,'b')
sym=[]
for l in open(DECOMP+'/config/GC6E01/symbols.txt'):
    m=re.match(r'^(\S+) = \.\w+:0x([0-9A-F]+);.*?size:0x([0-9A-F]+)',l)
    if m: sym.append((int(m.group(2),16),int(m.group(3),16),m.group(1)))
sym.sort()
keys=[s[0] for s in sym]
def name(x):
    i=bisect.bisect_right(keys,x)-1
    if i>=0 and sym[i][0]<=x<sym[i][0]+max(sym[i][1],1): return sym[i][2]
    return None
for n in ns:
    x=open(f'{A}/mem1-{n}.bin','rb').read(); y=open(f'{B}/mem1-{n}.bin','rb').read()
    if x==y: print(n,'identical'); continue
    o=subprocess.run(['cmp','-l',f'{A}/mem1-{n}.bin',f'{B}/mem1-{n}.bin'],capture_output=True,text=True).stdout
    idx=[int(l.split()[0])-1 for l in o.splitlines()]
    def code(i):
        w=i&~3; return (x[w+3]==0x20 or x[w]==0x20) and (y[w+3]==0x20 or y[w]==0x20)
    idx=[i for i in idx if not code(i)]
    if not idx: print(n,'identical but for code addresses'); continue
    runs=[]; s=idx[0]; p=s
    for i in idx[1:]:
        if i-p>32: runs.append((s,p)); s=i
        p=i
    runs.append((s,p))
    print(n,'bytes differ',len(idx),'runs',len(runs))
    for s,e in runs[:int(os.environ.get('SHOW','8'))]:
        ad=0x80000000+int(s); print('   %08x +%d %s  %s | %s'%(ad,e-s+1,name(ad),x[s:s+8].hex(),y[s:s+8].hex()))
shutil.rmtree(A); shutil.rmtree(B)
