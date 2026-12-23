# MBICE: Enumerating Isolated Maximal Balanced Cliques in Signed Networks

This repository contains the code, the experiment scripts and the raw measurements for the paper

> Mekala Kiran, Apurba Das, Suman Banerjee, Tathagata Ray.
> *Enumerating Isolated Maximal Balanced Cliques in Signed Networks.* Submitted to IEEE Access, 2026.

Given a signed graph and an integer ℓ ≥ 1, **MBICE** reports every maximal balanced clique whose *k* vertices have fewer than ℓ·*k* edges to the rest of the graph, each exactly once.

## Programs (`src/`)

| Program | Method in the paper | How it is invoked |
|---|---|---|
| `engine` | **ABIC++** (budgeted pivot search + anchor screening) | `MCE=tomiso LAZY=1 bin/engine <graph> <l>` |
| `abic` | **ABIC** (anchored budgeted search with rules R1–R6) | `bin/abic <graph> <l>` |
| `engine` | **TOMITA-F** (enumerate all maximal balanced cliques, then filter) | `MCE=tomita bin/engine <graph> <l>` |
| `delia_sc` | **D'Elia-SC** (algorithm of D'Elia et al. on the signed double cover; modes `size` and `combo`) | `bin/delia_sc <graph> size <l>` |
| `engine` | ablation variants: ABIC's search in the same engine, with / without screening; pivot search without screening | `MCE=abicb`, `MCE=abicb LAZY=1`, `MCE=tomiso` |
| `gstats` | dataset statistics (Table of datasets) | `bin/gstats <graph>` |

Every program prints the number of ℓ-isolated maximal balanced cliques (`l=<l> isolated=<count>`), the search time (reading the graph and the linear-time preprocessing excluded), the peak memory, and an order-independent hash of the output, so the outputs of different methods can be compared. Set `LIST=<file>` to write the cliques themselves.

All programs are single-threaded, standard C++17, and need no external library.

## Build

Linux / macOS:

    ./build.sh

Windows (MinGW-w64 g++ on the PATH, e.g. from MSYS2):

    build_windows.bat

The paper's experiments used GCC 13 (MinGW-w64), `-O2`, static linking, on Windows 11.

## Input format

One edge per line: `u v sign` (separated by spaces, tabs, commas or semicolons). A negative third column gives a negative edge; anything else, or no third column, gives a positive edge. Lines starting with `%` or `#` are ignored. Edge directions are ignored, self-loops are removed, and if a pair appears more than once, its first occurrence is kept. See `data/README.md` for the datasets and how they were prepared.

## Reproducing the experiments

Python 3.8+ (standard library only). Put the dataset files in `data/` (see `data/README.md`), build the programs, then:

    python run_windows.py --selftest     # about 1 minute
    python run_windows.py                # all 12 datasets x 11 values of l x 5 runs, resumable
    python analyze_windows.py            # results/FINAL_table.csv and results/summary.md
    python run_ablation.py               # ablation (Section VII-E), results/ablation_runs.csv
    python rerun_reps.py                 # extra repetitions: EP l=250 (10x), LIB l=1,20 (5x), results/rerun_reps.csv

Additional studies (Linux or Windows, same `bin/` and `data/`):

    python scripts/bruteforce_validator.py 1500   # independent brute-force check on small random signed graphs (Section VII-A)
    python scripts/run_pruning_components.py      # pruning components, node and anchor counts (Section VII-F)
    python scripts/answer_statistics.py           # size and faction statistics of the answers (Table "answers")

`run_windows.py` runs ℓ ∈ {1, 5, 10, 20, 30, 40, 50, 100, 150, 200, 250}, three repetitions per run (one on Libimseti), with a time limit of 7,200 s, and checks that all methods report the same count and output hash.

## Raw measurements (`results/`)

- `windows_runs.csv`: every run of the main experiments (1,860 runs): dataset, ℓ, method, repetition, status, search time, number of isolated cliques, output hash, peak memory.
- `FINAL_table.csv`: one row per (dataset, ℓ) with median times, speed-ups and the agreement check, as used in the paper.
- `ablation_runs.csv`: the ablation runs.
- `rerun_reps.csv`: the repeated runs on EP (ℓ = 250, 10 repetitions) and LIB (ℓ = 1 and 20, 5 repetitions).

These four files come from the main machine: Intel Celeron N4500 (2 cores, 1.10 GHz), 16 GB RAM, Windows 11 Pro.

The following files come from a second machine (Linux cloud container, 2 virtual cores, GCC `-O2`). Their node, anchor and answer counts do not depend on the machine; their times are not comparable with the main machine:

- `pruning_components_runs.csv`: 12 datasets × ℓ ∈ {1, 10, 50, 250} × 7 variants (336 runs), with search nodes, feasible and screened anchors, and output hashes.
- `answer_statistics.jsonl`: per dataset and ℓ, the number of answers, their size distribution and their faction sizes.
- `repeated_timings_cloud.csv`: 10 repetitions of EP at ℓ = 250 (ABIC++ and TOMITA-F).
- `bruteforce_validation.log`: summary of the brute-force validation (1,491 graphs, 5,964 instances, 0 errors).

## Citation

If you use this code, please cite the paper above (the full reference will be added after publication).

## License

MIT, see `LICENSE`.
