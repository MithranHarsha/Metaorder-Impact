# metaorder-impact

[![build and test](https://github.com/MithranHarsha/Metaorder-Impact/actions/workflows/ci.yml/badge.svg)](https://github.com/MithranHarsha/Metaorder-Impact/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**A simulation audit of a published method for measuring market impact without
private data.** Not a trading system. It builds markets whose true answer is set
by construction, runs five published methods on them blind, and reports what
comes back against what went in.

When a fund buys 500 BTC it doesn't send one order. It slices the position into
hundreds of child trades and feeds them in over minutes or hours, and the price
moves against it while it does. How much it moves is the central number in trade
execution, and across forty years of data, markets and asset classes it follows
a square root:

```
I(Q) ≈ Y · σ · (Q / V)^δ,        δ ≈ 1/2
```

`Q` is the parent order's size, `V` the day's volume, `σ` the day's volatility.
The exponent being 1/2 rather than 1 is why execution is expensive even for
small orders: the square root has infinite slope at the origin.

## The problem

Measuring δ means knowing which anonymous trades on the public tape belonged to
the same parent order. That mapping is private - it lives inside the fund that
sent the order - so every serious estimate of δ comes from proprietary data, and
nobody outside those firms can check the work.

[Maitrier, Loeper & Bouchaud (2025)](https://arxiv.org/abs/2503.18199) proposed a
way around it: assign random synthetic trader IDs to the trades on the public
tape, call each run of same-signed trades by one synthetic trader a metaorder,
and measure impact on those. The parent orders are invented, yet on EuroStoxx
futures and Paris equities the method reproduces the square-root law over four
decades of size, with the right prefactor, the right concave execution profile
and the right post-execution decay.

Which raises the question this repo exists to answer:

> Does that method **measure** δ, or does it only ever **confirm** δ = 1/2?

A method that returns 0.5 on a market whose true exponent is 0.3 cannot estimate
an exponent anywhere; it can only agree with the value everyone already expects.
It has never been run against a known answer - the one simulated check in the
literature uses a different proxy algorithm, handed the simulator's own size
distribution and execution rate, at a single true exponent of 1/2.

**The approach.** Simulate markets whose true exponent is set by construction and
known exactly. Run the published estimators on the resulting tape as if the
labels were unavailable. Plot what comes back against what went in.

## Status

Complete and running end to end. Nothing is stubbed: the list of functions that
threw rather than returning plausible zeros is empty.

- **Two market mechanisms, one order flow.** A propagator market where the
  exponent is imposed through a decay kernel and is tunable, and a latent order
  book where the square root emerges from eating locally linear liquidity and
  δ = 1/2 is structural. Both are driven from the same generated flow, so the
  comparison isolates the mechanism.
- **All five published groupings.** The synthetic-trader-ID mapping of
  2503.18199, the identity shuffle of 2502.16246, the size-informed proxy of
  2509.05065, the dominant-side runs of 2606.24019, and the parameter grid
  search of 2602.19590. Scored against the same known truth, which no published
  work has done.
- **Measurement built to be attacked.** Day-block bootstrap intervals, matched
  fit windows so the two arms are never compared over different support, four
  estimators, an errors-in-variables correction, and three nulls that each
  collapse the measured impact.
- **Robustness across markets.** The whole method comparison repeated on
  **20 independently seeded markets** per mechanism, because a ranking measured
  on one tape is not a ranking.
- **Real data.** 11 sessions of BTCUSDT from the public Binance archives,
  checksum-verified, 8.8M aggregate trades merged into 5.0M market orders.

**9 binaries · 96 tests · 15 figures · 30 result files · ~7,100 lines of C++ ·
~1,500 lines of research notes.** CI builds and tests on Ubuntu and macOS with
warnings as errors.

## Results

Every number in every figure was computed in C++ and written to `results/`
before any figure was drawn. The Python scripts draw and never compute, so no
figure can show a number that is not in a committed file. Regenerate all of it
with `scripts/reproduce.sh`.

### The main finding

| | |
|---|---|
| ![Reported exponent against true exponent](figures/fig1_recovery.png) | **The method tracks the truth and multiplies it.** A true exponent of 0.21 comes back as 0.31, 0.42 as 0.73, 0.76 as 1.33. It is not pinned to 1/2 - it is 1.5 to 1.75 times too large, the factor growing with the truth, and no confidence interval comes near. Read backwards, a market this method reports as a square root has a true exponent near 0.30. |
| ![Impact law on log-log axes](figures/fig2_impact_curves.png) | **The shape is right and the slope is wrong.** On log-log axes the reconstructed law is as clean and as straight as the oracle's. Nothing about the curve warns you that its exponent is inflated, which is why the bias has survived in the literature. |

### It is not one simulator, and the free parameter is not free

| | |
|---|---|
| ![One order flow priced two ways](figures/fig7_mechanism.png) | **Change the mechanism and the bias survives.** In a latent order book, where δ = 1/2 is structural rather than a parameter, the same order flow gives measured truth 0.52 and reported 0.62 to 0.75. The bias is not a property of how the first simulator makes prices. |
| ![Reported exponent against N](figures/fig3_n_dependence.png) | **The number of synthetic traders sets the answer.** Against a truth of 0.42 the reported exponent climbs monotonically from 0.58 at N = 4 to 0.82 at N = 100. The paper calls the result robust to N and tunes N to fix the prefactor, so that tuning step is choosing the exponent at the same time. |
| ![What the tuning step delivers](figures/fig8_tuning.png) | **Carried out properly, the tuning step delivers 1.05 to 1.37 times the truth** - and usually cannot be satisfied at all, because the reconstruction inflates the prefactor by factors of 2 to 11, so no N brings it down to 1/2. |

### All five methods, and whether the ranking survives

| | |
|---|---|
| ![All five groupings against one truth](figures/fig12_methods.png) | **A good method exists, and it is not the one everybody uses.** Dominant-side runs over short clock bins, from the newest and least cited of the five, land within 5% to 19% of the truth on both mechanisms. The synthetic-trader-ID mapping runs 12% to 85% high, its identity-shuffle variant up to 97%. Nobody could rank these before, because real data has no answer key. |
| ![The same comparison on twenty markets](figures/fig15_seed_sweep.png) | **The ranking survives twenty independent markets - and one method is exposed.** The gap between dominant-side runs and the synthetic-ID mapping is 10 to 20 times the seed-to-seed spread. But dominant-side runs over 30 s bins average a ratio of 0.977, the best single number in the table, while ranging from −4.4 to 6.9 across markets. It is a coin toss centred near the truth, and only a sweep can tell the difference. |
| ![The five methods on a real BTCUSDT tape](figures/fig13_real_data.png) | **On a real tape it all looks fine.** At the paper's own settings the method returns δ = 0.488 [0.389, 0.572] on BTCUSDT, an interval covering the square root. In simulation the same mapping returns 0.54 to 0.74 where the truth is 0.40. Across the five methods the real answers span a factor of four and nothing in the data says which is right. |

### Is the pipeline measuring impact at all?

| | |
|---|---|
| ![Three null tapes](figures/fig5_nulls.png) | **All three nulls collapse it.** Permuting sides, permuting the chronology, and replacing the price path with a random walk drop the t statistic on mean impact to 0.2, 0.8 and 2.8, against 182 and 296 on the unpermuted tape. The random-walk arm does not sit exactly on zero, and that is reported rather than rounded away. |
| ![Execution profile and decay](figures/fig6_profiles.png) | **The other two stylized facts come back in shape, not in size.** The concave profile during execution and the partial decay after it are both recovered, but the profile's concavity is overstated by the same factor as the impact law: 0.41 against 0.71. |
| ![Invented identities against permuted real ones](figures/fig11_identity_shuffle.png) | **Inventing identities is not the same as permuting real ones.** The identity shuffle is the published mapping with N taken from the truth, and its answer depends on the ownership distribution of the tape it runs on: 1.97 times the truth on the kernel market, 1.09 on the latent book. |

### Where the bias goes away, and how much is the recipe

| | |
|---|---|
| ![Where the bias goes away](figures/fig4_psi.png) | **The weakest point in the study, stated up front.** Where impact scales with trade size and sizes are dispersed, the reconstruction is nearly unbiased - 3% to 8% low. In that regime the measured truth also barely responds to the kernel, so the simulator is a poor instrument there, and the latent book is volume-sensitive and still biased 1.09 to 1.44. |
| ![Four estimators on one set of observations](figures/fig9_estimators.png) | **About a quarter of the apparent bias is the fitting recipe.** The same observations fitted four ways move the answer by roughly 25%, so the magnitude is estimator-dependent even though the direction is not. |
| ![Normalisation window, with a flat control](figures/fig14_normalisation.png) | **De-seasonalising helps and does not explain it.** On a tape with an intraday activity profile, fifteen-minute normalisation cuts the bias from 1.39 to 1.24. On a flat control tape it moves nothing, 3.5% across two decades of bin width. |
| ![How loosely the exponent is pinned down](figures/fig10_identifiability.png) | **Weakly identified, not unidentifiable.** Two markets whose reported exponents agree to within one error bar differ in truth by at most a factor of 1.20. The exponent is not a free parameter of anonymous data; it is just loosely constrained. |

## What this does not establish

The full version is in [notes/findings.md §21](notes/findings.md), which exists
to keep this list honest.

- **The bias is not universal.** With impact scaling with trade size and sizes
  dispersed, the reconstruction is nearly unbiased. That belongs in the abstract,
  not in a limitations paragraph.
- **The real tape settles nothing, by construction.** Eleven sessions of BTCUSDT
  with no labels is a demonstration of the problem, not a measurement of the
  exponent, and must not be quoted as one.
- **One asset, one venue, a fortnight.** Nothing here speaks to equities, to thin
  pairs, or to whether the same spread of answers appears elsewhere.
- **Both simulators are mine.** The bias is measured on two mechanisms, but not
  on anybody else's generator. That is the strongest remaining objection.
- **One of the five methods is implemented from prose.** The size-informed proxy
  is described in a paragraph rather than pseudocode, and two things it leaves
  open move its exponent more than the choice of market does. Its instability
  across mechanisms is the robust part; its particular numbers rank one reading.
- **The intraday profile is a cosine.** Real activity is not, so the
  de-seasonalising arm is only as realistic as that shape.

## Reproducing everything

```sh
cmake --preset release
cmake --build --preset release
scripts/reproduce.sh              # every number, then every figure (~10 min)
```

`reproduce.sh` carries the exact arguments each run was made with, because
several are not the binaries' defaults and a bare run quietly replaces a long
run with a short one. If anything under `results/` changes afterwards, the code
changed. 25 of the 30 files come back bit for bit; the rest are the real-data
table and two files from an earlier revision, both noted where they are used.

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev
```

Each experiment is its own binary, and each writes the CSV its figures are drawn
from:

| binary | question |
|---|---|
| `run_validation` | oracle against reconstruction across a range of true exponents |
| `run_latent` | does the bias survive a change of market mechanism? |
| `run_identification` | what does the published prefactor-tuning step deliver, and how weakly is the exponent pinned down? |
| `run_psi` | is the bias an artefact of sign-only impact? |
| `run_estimators` | how much of it belongs to the fitting recipe and to the normalisation window? |
| `run_checks` | nulls, the other two stylized facts, invented identities against permuted real ones |
| `run_methods` | all five published groupings, scored against one known truth |
| `run_seeds` | does that ranking survive on twenty independently seeded markets? |
| `run_binance` | the same methods on a real Binance tape, where nothing can be scored |

The real-data arm is the one piece `reproduce.sh` leaves out, since the archives
are large and not committed. The fetch script checksums each one before
extracting, and needs no account and no API key:

```sh
scripts/fetch_binance.sh BTCUSDT 2026-11-01 2026-11-11 spot data/raw
build/release/run_binance data/raw BTCUSDT results
```

The numbers quoted in the prose above were read off the committed result files
at the time of writing and are not auto-synced. The CSVs in `results/` and the
figures built from them are the source of truth; if the two ever disagree,
re-run the pipeline and believe the files.

## Repository layout

```
include/impact/        types, reconstruct, grouping, measure, estimate, nulls,
                       stylized, sim/ (flow, propagator, latent_book), data/
src/                   implementations
apps/                  one binary per experiment, plus study.hpp and methods.hpp
                       shared so two binaries cannot disagree about a method
tests/                 GoogleTest, 96 cases, one file per module
configs/               YAML parameter sets, committed beside the results
notes/                 the research - findings, method, related work
scripts/               reproduce.sh, fetch_binance.sh, figure scripts
results/               every number the notes and figures quote
figures/               the 15 figures, PNG and PDF
```

Three notes files carry the research, and they are the most useful things here:

- [notes/findings.md](notes/findings.md) - all 22 results, with their caveats and
  an explicit list of what is *not* established. The main document.
- [notes/method.md](notes/method.md) - the algorithm worked out against the full
  text of the paper, including the four points it leaves genuinely ambiguous.
- [notes/related_work.md](notes/related_work.md) - what already exists, and what
  is left that is ours.

## Licence

MIT, see [LICENSE](LICENSE). The Binance archives the real-data arm reads are
Binance's own and are not redistributed here; the fetch script downloads them
from their public endpoint.
