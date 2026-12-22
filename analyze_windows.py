#!/usr/bin/env python3
"""Summarise results/windows_runs.csv  ->  results/FINAL_table.csv and results/summary.md
   python analyze_windows.py"""
import collections, csv, math, os, statistics as st
os.chdir(os.path.dirname(os.path.abspath(__file__)))
R = [r for r in csv.DictReader(open(os.path.join('results', 'windows_runs.csv')))]
MBC = {'PPI': 4883, 'B-ALP': 12414, 'B-OTC': 19011, 'W-EL': 301923, 'W-RFA': 616076, 'TW-REF': 22655308,
       'SD': 786995, 'EP': 10399729, 'W-SG': 1274638, 'W-CF': 7783243, 'TW-SG': 4288593, 'LIB': 32943405}
T = collections.defaultdict(list); M = collections.defaultdict(list); K = collections.defaultdict(set); bad = []
for r in R:
    if r['status'] != 'ok': bad.append(r); continue
    k = (r['dataset'], int(r['l'])); K[k].add((r['isolated'], r['outhash']))
    T[k + (r['algo'],)].append(float(r['time_s']))
    if r['peak_mb']: M[k + (r['algo'],)].append(float(r['peak_mb']))
med = lambda d, k: st.median(d[k]) if d.get(k) else None
sp = lambda a, b: a / max(b, 1e-3) if a is not None and b is not None else None
rows, gm = [], collections.defaultdict(list)
for code in MBC:
    tf_lib = med(T, (code, 10, 'TOMITA-F'))
    for l in sorted({l for (d, l) in K if d == code}):
        k = (code, l); iso = int(next(iter(K[k]))[0])
        ds, dc = med(T, k + ('DELIA-SC',)), med(T, k + ('DELIA-SC-combo',))
        best = min(x for x in (ds, dc) if x is not None) if (ds or dc) else None
        a, p = med(T, k + ('ABIC',)), med(T, k + ('ABIC++',))
        tf = med(T, k + ('TOMITA-F',)) or (tf_lib if code == 'LIB' else None)
        rows.append(dict(code=code, l=l, isolated=iso, pct_of_MBC=round(100 * iso / MBC[code], 3), delia_size=ds, delia_combo=dc,
                         delia_best=best, tomita_f=tf, abic=a, abicpp=p, sp_abic=sp(best, a), sp_abicpp=sp(best, p),
                         sp_abicpp_vs_tomitaF=sp(tf, p), mem_delia_mb=med(M, k + ('DELIA-SC',)), mem_abicpp_mb=med(M, k + ('ABIC++',)),
                         agree='yes' if len(K[k]) == 1 else 'NO'))
        if best and best >= 0.05 and p and a and tf:
            gm['ABIC vs DElia'].append(best / max(a, 1e-3)); gm['ABIC++ vs DElia'].append(best / max(p, 1e-3))
            gm['ABIC++ vs TOMITA-F'].append(tf / max(p, 1e-3)); gm['DElia vs TOMITA-F'].append(tf / best)
with open(os.path.join('results', 'FINAL_table.csv'), 'w', newline='') as f:
    w = csv.DictWriter(f, list(rows[0])); w.writeheader(); w.writerows(rows)
g = lambda v: math.exp(sum(map(math.log, v)) / len(v))
with open(os.path.join('results', 'summary.md'), 'w') as f:
    f.write(f'# MBICE results ({len(R)} runs, {len(bad)} not ok)\n\n')
    f.write(f"Settings: {len(K)}; disagreements: {[k for k in K if len(K[k]) > 1] or 'none'}\n\n")
    f.write('| comparison | geomean | min | max | n |\n|---|---|---|---|---|\n')
    for name, v in gm.items(): f.write(f'| {name} | {g(v):.2f} | {min(v):.2f} | {max(v):.1f} | {len(v)} |\n')
    f.write('\n| code | l | isolated | % of MBC | DElia best s | TOMITA-F s | ABIC s | ABIC++ s | ABIC++ speedup | agree |\n|---|---|---|---|---|---|---|---|---|---|\n')
    fmt = lambda x: '' if x is None else (f'{x:.3f}' if isinstance(x, float) else str(x))
    for r in rows:
        f.write(f"| {r['code']} | {r['l']} | {r['isolated']} | {r['pct_of_MBC']} | {fmt(r['delia_best'])} | {fmt(r['tomita_f'])} | "
                f"{fmt(r['abic'])} | {fmt(r['abicpp'])} | {fmt(r['sp_abicpp'] and round(r['sp_abicpp'], 1))} | {r['agree']} |\n")
print(open(os.path.join('results', 'summary.md')).read())
if bad: print('NOT OK runs:', [(r['dataset'], r['l'], r['algo'], r['status']) for r in bad])
