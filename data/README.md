# Datasets

The dataset files are not included in this repository; they come from the public sources below. Put them in this folder under the file names given in the table: `run_windows.py` expects exactly these names.

| Code | File name | Original data | \|V\| | \|E\| |
|---|---|---|---:|---:|
| PPI | `ppi.csv` | signed *Drosophila* protein interactions (Vinayagam et al., Nature Methods 2014), from the [SSSNET repository](https://github.com/SherylHYX/SSSNET_Signed_Clustering) (`data/PPI/PPI.csv`) | 3,352 | 6,094 |
| B-ALP | `bitcoin_alpha_v2.signed.txt` | Bitcoin Alpha trust network (Kumar et al., ICDM 2016), [SNAP](https://snap.stanford.edu/data/soc-sign-bitcoin-alpha.html) | 3,783 | 14,124 |
| B-OTC | `bitcoin_otc_v2.signed.txt` | Bitcoin OTC trust network (Kumar et al., ICDM 2016), [SNAP](https://snap.stanford.edu/data/soc-sign-bitcoin-otc.html) | 5,881 | 21,492 |
| W-EL | `wikielections.signed.txt` | Wikipedia administrator elections (Leskovec et al., CHI 2010) | 7,115 | 100,693 |
| W-RFA | `wikirfa.csv` | Wikipedia requests for adminship (West et al., TACL 2014), from [PyTorch Geometric Signed Directed](https://github.com/SherylHYX/pytorch_geometric_signed_directed) | 11,259 | 171,562 |
| TW-REF | `twitterref.signed.txt` | Twitter referendum network (Ordozgoiti et al., WWW 2020) | 10,884 | 251,406 |
| SD | `slashdot.csv` | Slashdot (Leskovec et al., CHI 2010), from PyTorch Geometric Signed Directed | 82,140 | 500,481 |
| EP | `epinions.csv` | Epinions (Leskovec et al., CHI 2010), from PyTorch Geometric Signed Directed | 131,580 | 711,210 |
| W-SG | `wikisigned.signed.txt` | WikiSigned (Maniu et al., WWW 2011) | 138,564 | 712,337 |
| W-CF | `wikiconflict_v2.signed.txt` | WikiConflict (Brandes et al., WWW 2009) | 116,717 | 2,026,646 |
| TW-SG | `twittersg.signed.txt` | TwitterSG (Pougué-Biyong et al., WSDM 2023) | 753,944 | 3,662,415 |
| LIB | `libimseti_ge6.signed.txt` | Libimseti dating ratings (Brožovský and Petříček, 2007) | 220,970 | 17,233,144 |

\|V\| and \|E\| are after the preprocessing below; `bin/gstats <file>` prints them, so you can check a prepared file against this table.

## Preprocessing

- Edge directions are ignored and self-loops are removed.
- When both directions of a pair, or several records of the same pair, are present, the pair receives the sign of the sum of its weights (for LIB, of the average rating). Ties are broken by the most recent record when timestamps exist, and otherwise by the first record in the file; this affects less than 0.5% of the edges. No signed relation is discarded.
- LIB: ratings 1–5 are negative and 6–10 positive.
- The merged files list each undirected pair once as `u v sign` (or `u,v,sign`).
