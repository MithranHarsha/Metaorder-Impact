# metaorder-impact

[![build and test](https://github.com/MithranHarsha/Metaorder-Impact/actions/workflows/ci.yml/badge.svg)](https://github.com/MithranHarsha/Metaorder-Impact/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**A simulation audit of a published method for measuring market impact without
private data.** Not a trading system. It builds markets whose true answer is set
by construction, runs the published method on them blind, and reports what comes
back against what went in.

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

## The approach

Simulate markets whose true exponent is set by construction and known exactly.
Run the published estimator on the resulting tape as if the labels were
unavailable. Plot what comes back against what went in. If the estimate tracks
the truth, the method is an instrument and the thing to point it at is crypto,
where the whole tape is public. If not, that is a bias in a method people are
beginning to build on.

## What's here

C++20 does the numerics. Python only draws figures from the CSV the binaries
write; no fitting or aggregation happens there.

```
include/impact/     types, reconstruct, grouping, measure, estimate, nulls,
                    stylized, sim/, data/
src/                implementations
apps/               one binary per experiment
tests/              GoogleTest, 96 cases
configs/            YAML parameter sets
notes/              the research - findings, method, related work
scripts/            figure scripts; they draw, they never compute
results/            every number the notes and figures quote
figures/            the figures themselves
```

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

- [notes/findings.md](notes/findings.md) - every result, its caveats, and an
  explicit list of what is *not* established. The main document.
- [notes/method.md](notes/method.md) - the algorithm worked out against the full
  text of the paper, including the four points it leaves genuinely ambiguous.
- [notes/related_work.md](notes/related_work.md) - what already exists, and what
  is left that is ours.

## Building

```sh
cmake --preset dev          # Debug, warnings as errors
cmake --build --preset dev
ctest --preset dev
```

`release` is the optimised preset for simulation runs.

## Seeing it

Nothing needs building to look at the results. The figures are committed as PNG
and PDF, every number behind them is committed as CSV, and the full write-up is
in the notes.

```sh
open figures/fig1_recovery.png     # the main result
open figures/                      # all fourteen
less notes/findings.md             # all 21 results, with the caveats
```

| figure | what it shows | drawn from |
|---|---|---|
| `fig1_recovery` | the main one: reported exponent against true exponent, with the diagonal | `psi.csv` |
| `fig2_impact_curves` | the impact law on log-log axes, oracle against reconstructed | `curve_*.csv` |
| `fig3_n_dependence` | the reported exponent against N, with the truth | `identification_grid.csv` |
| `fig4_psi` | where the bias goes away | `psi.csv` |
| `fig5_nulls` | the three nulls | `nulls.csv` |
| `fig6_profiles` | impact during execution and after it | `profile_*.csv` |
| `fig7_mechanism` | one order flow, priced two ways | `latent.csv` |
| `fig8_tuning` | what the prefactor-tuning step delivers, and why it usually cannot be satisfied | `prefactor_tuning.csv` |
| `fig9_estimators` | how much of the gap belongs to the binning | `estimators.csv` |
| `fig10_identifiability` | how loosely anonymous data pins the exponent down | `identification_strictness.csv` |
| `fig11_identity_shuffle` | invented identities against permuted real ones | `identity_shuffle.csv` |
| `fig12_methods` | all five groupings, ratio to the truth, on both mechanisms | `methods.csv` |
| `fig13_real_data` | the same methods on BTCUSDT, where none of them is the truth | `real_table.csv` |
| `fig14_normalisation` | does normalising on intraday bins help? | `normalisation.csv` |
| `fig15_seed_sweep` | every method's ratio across twenty independently seeded markets | `seed_summary.csv` |

## Results

Nothing is stubbed. Both arms read the same simulated tape - one with the true
parent-order labels, the other seeing only times, signs and sizes.

**The method tracks the truth and multiplies it.** Propagator market, equal
volumes so the size variable is unambiguous, both arms fitted over the same
window: a true exponent of 0.21 comes back as 0.31, 0.42 as 0.73, 0.76 as 1.33.
The estimate is not pinned to 1/2 - it is 1.5 to 1.75 times too large, the
factor growing with the truth, and no confidence interval comes near. Read
backwards, a market this method reports as a square root has a true exponent
near 0.30.

![Reported exponent against true exponent, every point above the diagonal](figures/fig1_recovery.png)

**It is not an artefact of one simulator.** A latent order book, where the square
root emerges from eating locally linear liquidity and δ = 1/2 is structural
rather than a parameter, gives the same picture on the same order flow: measured
truth 0.52, reported 0.62 to 0.75 depending on N.

**The free parameter is not free.** The reported exponent rises monotonically
with N, from 0.58 at N = 4 to 0.82 at N = 100, against a truth of 0.42. N is
what the paper tunes to fix the prefactor, so that step sets the exponent too -
and carried out, it delivers 1.05 to 1.37 times the truth, where the criterion
can be satisfied at all.

**The pipeline is measuring impact.** Permuting sides, permuting the chronology,
and replacing the price path with a random walk drop the t statistic on mean
impact to 0.2, 0.8 and 2.8, against 182 and 296 on the unpermuted tape.

**Normalising on fifteen-minute bins helps, and is not the explanation.** On a
tape with an intraday activity profile, de-seasonalising cuts the bias from 1.39
to 1.24; on a flat control tape it moves nothing, 3.5% across two decades of bin
width.

**A good method exists - just not the one everybody uses.** All five published
ways of grouping anonymous flow now read one tape with the answer known.
Dominant-side runs over short clock bins, from the newest and least cited of
them, land within 5% to 19% of the truth on both mechanisms. The
synthetic-trader-ID mapping runs 12% to 85% high, and its identity-shuffle
variant up to 97%. What is missing is a way to tell which is which without
labels: of the two criteria in use, the order-splitting one selects the worst of
the five.

**That ranking survives twenty independent markets, and one method does not.**
Repeating the whole comparison on twenty separately seeded markets per
mechanism, the gap between dominant-side runs and the synthetic-ID mapping is
ten to twenty times the seed-to-seed spread. But dominant-side runs over 30 s
bins average a ratio of 0.977 on the kernel market, which on any single tape is
the best number in the table, while ranging from −4.4 to 6.9 across markets. It
is a coin toss centred near the truth, and only a sweep can tell the difference.

![All five published groupings scored against one known truth, on both mechanisms](figures/fig12_methods.png)

**On a real tape it all looks fine.** Eleven sessions of BTCUSDT, 8.8 million
aggTrades merged into 5.0 million market orders: at the paper's own settings the
method returns δ = 0.488 [0.389, 0.572], covering the square root. In simulation
the same mapping returns 0.54 to 0.74 where the truth is 0.40 and 0.56 to 0.73
where it is 0.50, so agreement with 1/2 is what it does rather than news about
the market. Across the five methods the real answers span a factor of four and
nothing in the data says which is right.

**What cuts the other way, in the abstract rather than a footnote.** Where impact
scales with trade size and sizes are dispersed, the reconstruction is nearly
unbiased - 3% to 8% low. The exponent is weakly identified rather than
unidentifiable: one error bar of agreement hides at most a 1.20× difference in
the truth. And one of the five methods, the size-informed proxy, is implemented
from a paragraph of prose rather than pseudocode, so its instability across
mechanisms is the robust part and its particular numbers are not.

Every number above regenerates from source with one command, which also
redraws the figures:

```sh
scripts/reproduce.sh
```

It carries the exact arguments each run was made with, because several of them
are not the binaries' defaults and a bare run quietly replaces a long run with
a short one. If anything under `results/` changes afterwards, the code changed.

The real-data arm is the one piece it leaves out, since the archives are large
and not committed. The fetch script checksums each one before extracting, and
needs no account and no API key:

```sh
scripts/fetch_binance.sh BTCUSDT 2026-11-01 2026-11-11 spot data/raw
build/release/run_binance data/raw BTCUSDT results
```

## Licence

MIT, see [LICENSE](LICENSE). The Binance archives the real-data arm reads are
Binance's own and are not redistributed here; the fetch script downloads them
from their public endpoint.
