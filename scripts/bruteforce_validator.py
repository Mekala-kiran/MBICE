#!/usr/bin/env python3
"""Independent brute-force validation (paper Section VII-A, Correctness).
Written from the definitions only; shares no code with the C++ programs.
Usage: python scripts/bruteforce_validator.py [number_of_graphs]   (paper: 1500)"""
# Independent brute-force check of MBICE (written from the definitions only; shares no code with the C++ programs)
import itertools,random,subprocess,os,collections,sys
import os, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = '.exe' if os.name == 'nt' else ''
def B(name): return os.path.join(ROOT, 'bin', name + EXE)
DATA = os.path.join(ROOT, 'data')
def brute(n,E,l):
    adj={v:{} for v in range(1,n+1)}
    for (a,b),s in E.items(): adj[a][b]=s; adj[b][a]=s
    V=[v for v in adj if adj[v]]; deg={v:len(adj[v]) for v in V}
    def isclique(C): return all(b in adj[a] for a,b in itertools.combinations(C,2))
    def balanced(C):
        C=list(C); sig={C[0]:1}
        for v in C[1:]: sig[v]=adj[C[0]][v]
        return all(adj[a][b]==sig[a]*sig[b] for a,b in itertools.combinations(C,2))
    bal=[frozenset(C) for k in range(1,len(V)+1) for C in itertools.combinations(V,k) if isclique(C) and balanced(C)]
    S=set(bal); out=set(); eq=0
    for C in bal:
        if any((C|{w}) in S for w in V if w not in C): continue      # maximal among balanced cliques
        k=len(C); de=sum(deg[v] for v in C)-k*(k-1)
        if de==l*k: eq+=1
        if de<l*k: out.add(C)
    return out,eq
def prog(cmd,env,path):
    lf=path+'.list'; e=dict(os.environ,**env,LIST=lf)
    subprocess.run(cmd,env=e,capture_output=True,timeout=60)
    rows=[l.split() for l in open(lf) if l.strip()] if os.path.exists(lf) else []
    if os.path.exists(lf): os.remove(lf)
    sets=[frozenset(int(t[:-1]) for t in r) for r in rows]
    # check faction labels are consistent with signs
    return sets,rows
random.seed(20261222); stats=collections.Counter(); bad=0
P=[('ABIC++',lambda p,l:[B('engine'),p,l],{'MCE':'tomiso','LAZY':'1'}),('ABIC',lambda p,l:[B('abic'),p,l],{}),('TOMITA-F',lambda p,l:[B('engine'),p,l],{'MCE':'tomita'}),('D\'Elia-SC',lambda p,l:[B('delia_sc'),p,'size',l],{}),('D\'Elia-SC combo',lambda p,l:[B('delia_sc'),p,'combo',l],{})]
N=int(sys.argv[1]) if len(sys.argv)>1 else 400
for it in range(N):
    n=random.randint(4,10); dens=random.choice([0.3,0.5,0.7,0.9]); kind=random.choice(['mixed','mixed','allpos','allneg','planted'])
    E={}
    part={v:random.choice([1,-1]) for v in range(1,n+1)}
    for a,b in itertools.combinations(range(1,n+1),2):
        if random.random()<dens:
            if kind=='allpos': s=1
            elif kind=='allneg': s=-1
            elif kind=='planted': s=part[a]*part[b] if random.random()<0.9 else -part[a]*part[b]
            else: s=random.choice([1,-1])
            E[(a,b)]=s
    if not E: continue
    path=os.path.join(tempfile.gettempdir(),'bf_g.txt'); open(path,'w').write(''.join(f'{a} {b} {s}\n' for (a,b),s in E.items()))
    for l in (1,2,3,5):
        ref,eq=brute(n,E,l); stats['eq_boundary']+=eq; stats['answers']+=len(ref); stats['instances']+=1; stats[kind]+=1
        for name,cmd,env in P:
            sets,rows=prog(cmd(path,str(l)),env,path)
            if len(sets)!=len(set(sets)): bad+=1; print('DUP',name,it,l)
            if set(sets)!=ref: bad+=1; print('MISMATCH',name,it,l,sorted(map(sorted,ref)),sorted(map(sorted,sets)))
            for r in rows:   # faction labels must match the signs
                sg={int(t[:-1]):(1 if t[-1]=='+' else -1) for t in r}
                for a,b in itertools.combinations(sg,2):
                    s=E.get((min(a,b),max(a,b)))
                    if s!=sg[a]*sg[b]: bad+=1; print('FACTION',name,it,l,r); break
        # switching invariance: flip all signs at a random vertex set; answers' vertex sets must not change
        X=set(v for v in range(1,n+1) if random.random()<0.5)
        E2={(a,b):(-s if (a in X)!=(b in X) else s) for (a,b),s in E.items()}
        open(path,'w').write(''.join(f'{a} {b} {s}\n' for (a,b),s in E2.items()))
        s2,_=prog([B('engine'),path,str(l)],{'MCE':'tomiso','LAZY':'1'},path)
        if set(s2)!=ref: bad+=1; print('SWITCH',it,l)
        stats['switch_checks']+=1
        open(path,'w').write(''.join(f'{a} {b} {s}\n' for (a,b),s in E.items()))
print(dict(stats),'errors',bad)
