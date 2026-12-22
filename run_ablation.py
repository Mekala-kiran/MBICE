#!/usr/bin/env python3
"""MBICE ablation on the same machine as the main experiments. Python 3.8+, standard library only.

  python run_ablation.py              # full ablation (resumable: just start it again after an interruption)
  python run_ablation.py --only PPI   # one dataset

It reuses run_windows.py (same datasets, same l values, same timing and logs) and adds three variants of
the shared search engine, so that each step from ABIC to ABIC++ can be measured separately:

  ENGINE-ABIC        engine MCE=abicb          ABIC's own search (same rules, same branching) in the engine's data structures
  ENGINE-ABIC+SCREEN engine MCE=abicb LAZY=1   the same, plus anchor screening
  TOMITA+ISO         engine MCE=tomiso         Tomita pivoting with ABIC's isolation bounds, no screening

ABIC and ABIC++ (= TOMITA+ISO + screening) are already in results/windows_runs.csv and are not re-run.
Results go to results/ablation_runs.csv (a separate file; windows_runs.csv is not touched).
reps 3 (LIB 1), timeout 7200 s.
"""
import argparse, csv, os, sys, time
import run_windows as RW

VARIANTS = {
    'ENGINE-ABIC':        (lambda f, l: [RW.B('engine'), f, str(l)], {'MCE': 'abicb'}),
    'ENGINE-ABIC+SCREEN': (lambda f, l: [RW.B('engine'), f, str(l)], {'MCE': 'abicb', 'LAZY': '1'}),
    'TOMITA+ISO':         (lambda f, l: [RW.B('engine'), f, str(l)], {'MCE': 'tomiso'}),
}
RW.ALGOS.update(VARIANTS)
FIELDS = RW.FIELDS + ['nodes', 'anchors']

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--only', nargs='*')
    ap.add_argument('--timeout', type=int, default=7200); ap.add_argument('--reps', type=int, default=3)
    a = ap.parse_args()
    os.makedirs('results', exist_ok=True); out = os.path.join('results', 'ablation_runs.csv'); done = set()
    if os.path.exists(out):
        for r in csv.DictReader(open(out)): done.add((r['dataset'], r['l'], r['algo'], r['rep']))
    jobs = []
    for code, fn in RW.DATASETS:
        if a.only and code not in a.only: continue
        for l in RW.LS:
            for algo in VARIANTS:
                for rep in range(1 if code == 'LIB' else a.reps): jobs.append((code, fn, l, algo, rep))
    todo = [j for j in jobs if (j[0], str(j[2]), j[3], str(j[4])) not in done]
    print(f'{len(jobs)} runs in plan, {len(jobs) - len(todo)} already done, {len(todo)} to go. Machine: {RW.MACHINE}', flush=True)
    with open(out, 'a', newline='') as f:
        w = csv.DictWriter(f, FIELDS)
        if not done: w.writeheader()
        for i, (code, fn, l, algo, rep) in enumerate(todo, 1):
            path = os.path.join('data', fn)
            r = RW.run(algo, path, l, a.timeout); r.update(dataset=code, l=l, algo=algo, rep=rep)
            try: txt = open(os.path.join('logs', f'{os.path.basename(path)}_l{l}_{algo}.log')).read()
            except OSError: txt = ''
            r['nodes'] = RW.first(txt, 'nodes'); r['anchors'] = RW.first(txt, 'anchors')
            w.writerow(r); f.flush()
            print(f"[{i}/{len(todo)}] {time.strftime('%H:%M:%S')} {code} l={l} {algo} rep={rep}: {r['status']} "
                  f"time={r['time_s']}s isolated={r['isolated']} nodes={r['nodes']}", flush=True)
    print('ALL DONE.', flush=True)
