#!/usr/bin/env python3
"""Extra repetitions requested by the reviewer (Comment 9). Same machine, same binaries as the paper.

  python rerun_reps.py            (resumable: start it again after an interruption)

Plan (about 2-2.5 hours on the Celeron PC):
  EP  l=250 : ABIC++ and TOMITA-F, 10 repetitions each
  LIB l=1, 20 : ABIC++, ABIC, DELIA-SC (size), DELIA-SC-combo, 5 repetitions each
  LIB       : TOMITA-F (independent of l, run at l=10), 5 repetitions
Results: results/rerun_reps.csv  (median and IQR are printed at the end)
Close other programs while it runs.
"""
import csv, os, statistics as st, time
import run_windows as rw

PLAN = [('EP', 'epinions.csv', 250, a, 10) for a in ('ABIC++', 'TOMITA-F')]
PLAN += [('LIB', 'libimseti_ge6.signed.txt', l, a, 5) for l in (1, 20) for a in ('ABIC++', 'ABIC', 'DELIA-SC', 'DELIA-SC-combo')]
PLAN += [('LIB', 'libimseti_ge6.signed.txt', 10, 'TOMITA-F', 5)]

out = os.path.join('results', 'rerun_reps.csv'); done = set()
if os.path.exists(out):
    for r in csv.DictReader(open(out)): done.add((r['dataset'], r['l'], r['algo'], r['rep']))
jobs = [(c, f, l, a, k) for c, f, l, a, n in PLAN for k in range(n) if (c, str(l), a, str(k)) not in done]
print(f'{len(jobs)} runs to go', flush=True)
with open(out, 'a', newline='') as fh:
    w = csv.DictWriter(fh, rw.FIELDS)
    if not done: w.writeheader()
    for i, (c, f, l, a, k) in enumerate(jobs, 1):
        r = rw.run(a, os.path.join('data', f), l, 7200); r.update(dataset=c, l=l, algo=a, rep=k)
        w.writerow(r); fh.flush()
        print(f"[{i}/{len(jobs)}] {time.strftime('%H:%M:%S')} {c} l={l} {a} rep={k}: {r['status']} time={r['time_s']}s isolated={r['isolated']}", flush=True)

rows = list(csv.DictReader(open(out)))
print('\nSUMMARY (search time in s): median [Q1, Q3]  min-max')
for c, f, l, a, n in PLAN:
    t = sorted(float(r['time_s']) for r in rows if r['dataset'] == c and r['l'] == str(l) and r['algo'] == a and r['status'] == 'ok')
    if len(t) >= 2:
        q = st.quantiles(t, n=4)
        print(f'{c:4s} l={l:<4d} {a:15s} n={len(t):2d}  {st.median(t):9.3f} [{q[0]:.3f}, {q[2]:.3f}]  {t[0]:.3f}-{t[-1]:.3f}')
print('DONE. Send results/rerun_reps.csv')
