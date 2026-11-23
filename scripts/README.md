# Scripts

`reproduce.sh` regenerates every committed number and redraws every figure, in
one command. It holds the exact arguments each run was made with: the binaries
all take `[n_days] [n_boot]`, several of the committed runs use something other
than the defaults, and running one bare replaces a long run with a short one
with no error. Twenty-five of the twenty-eight files in `results/` come back
bit for bit; the other three are the real-data table, which needs archives that
are not committed, and the two files from an earlier revision noted below.

# Figure scripts

The numerical pipeline is C++. These scripts do nothing but read what the C++
binaries write into `results/` and draw figures. No fitting, no filtering, no
aggregation happens here - if a number appears in a figure, it was computed in
C++ and is in a file under `results/`.

Every figure is produced by a script, never by hand in a notebook.

`fetch_binance.sh` is the exception to "these scripts only draw": it downloads
the public aggTrades archives, checks each against its published checksum and
refuses to extract one that does not match. A truncated download produces a
short tape rather than an error, and a short tape produces a plausible wrong
number.

```sh
scripts/fetch_binance.sh BTCUSDT 2026-11-01 2026-11-11 spot data/raw
build/release/run_binance data/raw BTCUSDT results
```

```sh
python scripts/make_figures.py --results results --out figures
```

A figure whose input file is missing is skipped with a message rather than
drawn from whatever happens to be lying around. CI redraws all of them from the
committed CSVs on every push, so the results and the scripts cannot drift apart
without the build going red.

## Contract

| File | Written by | Holds |
|---|---|---|
| `validation.csv` / `.json` | `run_validation` | oracle against reconstruction over a range of true exponents, both volume regimes; `matched_window = 1` fixes both arms to one window, `0` fits each over its own |
| `oracle_measurement.csv` | `run_validation` | the oracle alone, fitted over the whole range and over the top decade of `Q/V_D` |
| `oracle_sweep.csv` / `.json` | an earlier revision | the oracle with `x = Q/V_D` against `x = n/trades_D`; no current binary writes it, and the comparison it supports is the one in findings §1 and §2a |
| `curve_<arm>_<regime>.csv` | `run_validation` | `x_mean,y_mean,count` - the binned impact law itself |
| `latent.csv` | `run_latent` | the same comparison under both market mechanisms, on one order flow |
| `identification_grid.csv` | `run_identification` | every (true exponent, N, frequency law) cell, with what the reconstruction reports |
| `prefactor_tuning.csv` | `run_identification` | the N the published tuning step selects, and the exponent it delivers |
| `identification_strictness.csv` | `run_identification` | how far apart two true exponents can be while the anonymous output still looks the same |
| `identification_pairs.csv` | `run_identification` | the pairs themselves |
| `psi.csv` | `run_psi` | the study repeated with impact scaling with trade size |
| `estimators.csv` | `run_estimators` | the same observations fitted four ways |
| `eiv.csv` | `run_estimators` | the attenuation correction, against the count-based reference |
| `nulls.csv` | `run_checks` | mean impact and its t statistic on each null tape |
| `profile_{execution,decay}_<arm>.csv` | `run_checks` | `z,mean_I,stderr_I,count` |
| `profile_summary.csv` | `run_checks` | the concavity exponent and what survives to four durations |
| `identity_shuffle.csv` | `run_checks` | invented identities against permuted real ones |
| `methods.csv` | `run_methods` | all five published groupings against one known truth |
| `seed_sweep.csv` | `run_seeds` | the same comparison on each of twenty independently seeded markets |
| `seed_summary.csv` | `run_seeds` | each method's spread across those markets: mean, sd, range and rms distance from the truth |
| `method_selection.csv` | `run_methods` | what each label-free tuning criterion selects, and what it delivers |
| `normalisation.csv` | `run_estimators` | whole-session against intraday normalisation, on a flat tape and a profiled one |
| `real_table.csv` | `run_binance` | the same methods on a real Binance tape, with no truth to score against |

## Figures

| Script output | Shows |
|---|---|
| `fig1_recovery` | the main one: reported exponent against true exponent, with the diagonal |
| `fig2_impact_curves` | the impact law on log-log axes, oracle against reconstructed |
| `fig3_n_dependence` | the reported exponent against N, with the truth |
| `fig4_psi` | where the bias goes away |
| `fig5_nulls` | the three nulls |
| `fig6_profiles` | impact during execution and after it |
| `fig7_mechanism` | one order flow, priced two ways |
| `fig8_tuning` | what the prefactor-tuning step delivers, and why it usually cannot be satisfied |
| `fig9_estimators` | how much of the gap belongs to the binning |
| `fig10_identifiability` | how loosely anonymous data pins the exponent down |
| `fig11_identity_shuffle` | invented identities against permuted real ones |
| `fig12_methods` | all five groupings, ratio to the truth, on both mechanisms |
| `fig13_real_data` | the same methods on BTCUSDT, where none of them is the truth |
| `fig14_normalisation` | does normalising on intraday bins help? |
| `fig15_seed_sweep` | every method's ratio across twenty markets, mean and full range |

## Style

`style.py` holds the shared look. Three categorical colours, assigned in a fixed
order and checked for colour-vision separation rather than picked by eye; one
hue light-to-dark where the thing being shown is a magnitude; a recessive grid;
and a direct label wherever a series colour is too light to carry identity on
its own. Guides like `y = x` are grey, never a series colour, so they cannot be
mistaken for data.
