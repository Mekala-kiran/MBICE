#!/usr/bin/env python3
"""Size and faction statistics of the answers (paper Table "answers").
Output: results/answer_statistics.jsonl (appends)"""
import subprocess,os,collections,json,sys
import os, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = '.exe' if os.name == 'nt' else ''
def B(name): return os.path.join(ROOT, 'bin', name + EXE)
DATA = os.path.join(ROOT, 'data')
D={'PPI':'ppi.csv','B-ALP':'bitcoin_alpha_v2.signed.txt','B-OTC':'bitcoin_otc_v2.signed.txt','W-EL':'wikielections.signed.txt','W-RFA':'wikirfa.csv','TW-REF':'twitterref.signed.txt','SD':'slashdot.csv','EP':'epinions.csv','W-SG':'wikisigned.signed.txt','W-CF':'wikiconflict_v2.signed.txt','TW-SG':'twittersg.signed.txt','LIB':'libimseti_ge6.signed.txt'}
order=['PPI','B-ALP','B-OTC','W-EL','W-RFA','TW-REF','SD','EP','W-SG','W-CF','TW-SG','LIB']
out=open(os.path.join(ROOT,'results','answer_statistics.jsonl'),'a')
for ds in order:
  for l in [1,10,50,250]:
    lf=os.path.join(tempfile.gettempdir(),f'fac_{ds}_{l}.list')
    e=dict(os.environ,MCE='tomiso',LAZY='1',LIST=lf)
    subprocess.run([B('engine'),os.path.join(DATA, D[ds]),str(l)],env=e,capture_output=True)
    tot=two=two3=0; minside=collections.Counter(); size=collections.Counter()
    for line in open(lf):
        t=line.split()
        if not t: continue
        p=sum(1 for x in t if x[-1]=='+'); m=len(t)-p
        tot+=1; size[len(t)]+=1
        if p and m:
            two+=1; minside[min(p,m)]+=1
            if len(t)>=3: two3+=1
    os.remove(lf)
    rec=dict(ds=ds,l=l,total=tot,two=two,two_ge3=two3,ge3=sum(v for k,v in size.items() if k>=3),minside=dict(minside),size=dict(size))
    out.write(json.dumps(rec)+'\n'); out.flush(); print(ds,l,tot,two,two3,rec['ge3'],flush=True)
