#!/usr/bin/env python3
"""Pruning-component study (paper Section VII-F, Tables "components" and "anchors").
Variants: ABIC, ABIC with the D'Elia test (DELIA=1), without R4 (NOR4=1), without the core test (NOCORE=1),
without the budget (NOBUDGET=1), ABIC++ and TOMITA+ISO. Output: results/pruning_components_runs.csv"""
import subprocess,os,re,csv,sys,time,itertools
import os, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = '.exe' if os.name == 'nt' else ''
def B(name): return os.path.join(ROOT, 'bin', name + EXE)
DATA = os.path.join(ROOT, 'data')
from concurrent.futures import ThreadPoolExecutor
D={'PPI':'ppi.csv','B-ALP':'bitcoin_alpha_v2.signed.txt','B-OTC':'bitcoin_otc_v2.signed.txt','W-EL':'wikielections.signed.txt','W-RFA':'wikirfa.csv','TW-REF':'twitterref.signed.txt','SD':'slashdot.csv','EP':'epinions.csv','W-SG':'wikisigned.signed.txt','W-CF':'wikiconflict_v2.signed.txt','TW-SG':'twittersg.signed.txt','LIB':'libimseti_ge6.signed.txt'}
V={'ABIC':{},'ABIC-DELIA':{'DELIA':'1'},'ABIC-NOR4':{'NOR4':'1'},'ABIC-NOCORE':{'NOCORE':'1'},'ABIC-NOBUDGET':{'NOBUDGET':'1'},'ABIC++':{'MCE':'tomiso','LAZY':'1'},'TOMITA+ISO':{'MCE':'tomiso'}}
jobs=[(d,l,v) for d in D for l in (1,10,50,250) for v in V]
out=os.path.join(ROOT,'results','pruning_components_runs.csv'); done=set()
if os.path.exists(out):
    for r in csv.DictReader(open(out)): done.add((r['dataset'],r['l'],r['variant']))
f=open(out,'a',newline=''); w=csv.writer(f)
if not done: w.writerow(['dataset','l','variant','status','time_s','isolated','nodes','feasible','anchors_total','lazy_skipped','prune_R4','outhash']); f.flush()
def run(j):
    d,l,v=j
    if (d,str(l),v) in done: return None
    exe=B('engine') if v in('ABIC++','TOMITA+ISO') else B('abic')
    env=dict(os.environ,**V[v])
    try:
        p=subprocess.run([exe,os.path.join(DATA, D[d]),str(l)],env=env,capture_output=True,text=True,timeout=600); t=p.stdout; st='ok'
    except subprocess.TimeoutExpired: t=''; st='timeout'
    g=lambda k:(re.search(k+r'=([^ \n]+)',t) or [None,''])[1]
    an=g('anchors_feasible') or g('anchors')
    fe,tot=(an.split('/')+[''])[:2] if an else ('','')
    return [d,l,v,st,g('time'),(re.search(r'isolated=(\d+)\s*$',t) or [None,''])[1],g(' nodes') or g('nodes'),fe,tot,g('lazy_skipped'),g('prune_R4'),g('outhash')]
with ThreadPoolExecutor(2) as ex:
    for r in ex.map(run,jobs):
        if r: w.writerow(r); f.flush(); print(r[:7],flush=True)
