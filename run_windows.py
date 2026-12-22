#!/usr/bin/env python3
"""MBICE final experiments on Windows (works on Linux too). Python 3.8+, standard library only.

  python run_windows.py --selftest        # 1 minute: checks the executables give the known outputs
  python run_windows.py                   # full run (resumable: just start it again after an interruption)
  python run_windows.py --skip-lib        # everything except Libimseti
  python run_windows.py --only LIB        # one dataset
  python analyze_windows.py               # tables from results/windows_runs.csv

Settings (identical to the paper):
  datasets  11 signed / rating networks in data/ (codes PPI ... LIB), smallest first
  l         1, 5, 10, 20, 30, 40, 50, 100, 150, 200, 250
  algos     ABIC++ (engine MCE=tomiso LAZY=1), ABIC, TOMITA-F (engine MCE=tomita = enumerate all, then filter),
            DELIA-SC (size mode), DELIA-SC-combo (combo mode)
  reps      3 (median reported); LIB 1
  TOMITA-F  its time does not depend on l, so on LIB it is run once (l = 10)
  timeout   7200 s per run
"""
import argparse, csv, os, platform, re, subprocess, sys, time

ROOT = os.path.dirname(os.path.abspath(__file__)); os.chdir(ROOT)
EXE = '.exe' if os.name == 'nt' else ''
B = lambda name: os.path.join('bin', name + EXE)
DATASETS = [('PPI', 'ppi.csv'), ('B-ALP', 'bitcoin_alpha_v2.signed.txt'), ('B-OTC', 'bitcoin_otc_v2.signed.txt'),
            ('W-EL', 'wikielections.signed.txt'), ('W-RFA', 'wikirfa.csv'), ('TW-REF', 'twitterref.signed.txt'),
            ('SD', 'slashdot.csv'), ('EP', 'epinions.csv'), ('W-SG', 'wikisigned.signed.txt'),
            ('W-CF', 'wikiconflict_v2.signed.txt'), ('TW-SG', 'twittersg.signed.txt'), ('LIB', 'libimseti_ge6.signed.txt')]
LS = [1, 5, 10, 20, 30, 40, 50, 100, 150, 200, 250]
ALGOS = {
    'ABIC++':         (lambda f, l: [B('engine'), f, str(l)], {'MCE': 'tomiso', 'LAZY': '1'}),
    'ABIC':           (lambda f, l: [B('abic'), f, str(l)], {}),
    'TOMITA-F':       (lambda f, l: [B('engine'), f, str(l)], {'MCE': 'tomita'}),
    'DELIA-SC':       (lambda f, l: [B('delia_sc'), f, 'size', str(l)], {}),
    'DELIA-SC-combo': (lambda f, l: [B('delia_sc'), f, 'combo', str(l)], {}),
}
FIELDS = ['dataset', 'l', 'algo', 'rep', 'status', 'wall_s', 'load_s', 'time_s', 'isolated', 'outhash', 'peak_mb', 'n', 'm', 'machine']
MACHINE = f'{platform.node()}|{platform.processor()}|{platform.system()} {platform.release()}'

def first(txt, key):
    m = re.search(rf'\b{key}=([^\s]+)', txt); return m.group(1) if m else ''

def run(algo, path, l, timeout):
    mk, extra = ALGOS[algo]; env = dict(os.environ)
    for k in ('MCE', 'LAZY', 'LIST', 'AF'): env.pop(k, None)
    env.update(extra); t = time.perf_counter()
    try:
        r = subprocess.run(mk(path, l), env=env, capture_output=True, text=True, timeout=timeout)
        txt, status = r.stdout + r.stderr, ('ok' if r.returncode == 0 else f'error{r.returncode}')
    except subprocess.TimeoutExpired: txt, status = '', 'timeout'
    wall = time.perf_counter() - t
    os.makedirs('logs', exist_ok=True)
    open(os.path.join('logs', f'{os.path.basename(path)}_l{l}_{algo}.log'), 'w').write(txt)
    iso = re.search(rf'\bl={l} isolated=(\d+)', txt); kb = first(txt, 'vmhwm_kb')
    return dict(status=status, wall_s=f'{wall:.3f}', load_s=first(txt, 'load').rstrip('s'), time_s=first(txt, 'time').rstrip('s'),
                isolated=iso.group(1) if iso else '', outhash=first(txt, 'outhash'),
                peak_mb=f'{int(kb) / 1024:.0f}' if kb and kb.lstrip('-').isdigit() and int(kb) > 0 else '',
                n=first(txt, 'n'), m=first(txt, 'm'), machine=MACHINE)

def selftest():
    # reference outputs at l = 10 from the paper machine (count, order-independent output hash)
    expect = {('PPI', 'ppi.csv'): ('3644', '6da1934444e93414:21087cd43e36aaf8'),
              ('B-ALP', 'bitcoin_alpha_v2.signed.txt'): ('1473', '377a325462d185dc:fb4cc688c9c528bc'),
              ('B-OTC', 'bitcoin_otc_v2.signed.txt'): ('2030', '99095409c3f40c8c:c8b12de3748437c4')}
    ok = True
    for (code, fn), (cnt, h) in expect.items():
        res = {a: run(a, os.path.join('data', fn), 10, 600) for a in ALGOS}
        keys = {(r['isolated'], r['outhash']) for r in res.values()}
        good = all(r['status'] == 'ok' for r in res.values()) and keys == {(cnt, h)}
        ok &= good
        print(f"{code:6s} l=10  expected {cnt:>5}  got {[r['isolated'] for r in res.values()]}  "
              f"{'OK' if good else 'FAILED'}  times {[r['time_s'] for r in res.values()]}")
    print('SELFTEST', 'PASSED' if ok else 'FAILED (send the logs/ folder)'); return ok

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--selftest', action='store_true'); ap.add_argument('--only', nargs='*')
    ap.add_argument('--skip-lib', action='store_true'); ap.add_argument('--timeout', type=int, default=7200)
    ap.add_argument('--reps', type=int, default=3); a = ap.parse_args()
    if a.selftest: sys.exit(0 if selftest() else 1)
    os.makedirs('results', exist_ok=True); out = os.path.join('results', 'windows_runs.csv'); done = set()
    if os.path.exists(out):
        for r in csv.DictReader(open(out)): done.add((r['dataset'], r['l'], r['algo'], r['rep']))
    jobs = []
    for code, fn in DATASETS:
        if a.only and code not in a.only: continue
        if a.skip_lib and code == 'LIB': continue
        for l in LS:
            for algo in ALGOS:
                if code == 'LIB' and algo == 'TOMITA-F' and l != 10: continue
                for rep in range(1 if code == 'LIB' else a.reps): jobs.append((code, fn, l, algo, rep))
    todo = [j for j in jobs if (j[0], str(j[2]), j[3], str(j[4])) not in done]
    print(f'{len(jobs)} runs in plan, {len(jobs) - len(todo)} already done, {len(todo)} to go. Machine: {MACHINE}', flush=True)
    with open(out, 'a', newline='') as f:
        w = csv.DictWriter(f, FIELDS)
        if not done: w.writeheader()
        for i, (code, fn, l, algo, rep) in enumerate(todo, 1):
            r = run(algo, os.path.join('data', fn), l, a.timeout); r.update(dataset=code, l=l, algo=algo, rep=rep)
            w.writerow(r); f.flush()
            print(f"[{i}/{len(todo)}] {time.strftime('%H:%M:%S')} {code} l={l} {algo} rep={rep}: {r['status']} "
                  f"time={r['time_s']}s isolated={r['isolated']} mem={r['peak_mb']}MB", flush=True)
    print('ALL DONE. Now run:  python analyze_windows.py', flush=True)
