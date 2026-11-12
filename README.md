# metaorder-impact

When a fund buys 500 BTC, it doesn't send one order. It slices the position into
hundreds of small child trades and feeds them into the market over minutes or
hours. The price moves against it while it does. How much it moves is the
single most important number in trade execution, and across forty years of data,
markets, and asset classes it follows a square root:

```
I(Q) ≈ Y · σ · (Q / V)^δ,        δ ≈ 1/2
```

`Q` is the size of the parent order, `V` the day's volume, `σ` the day's
volatility, and `I` the price move in the direction of trading. The exponent
being 1/2 rather than 1 is why execution costs are brutal even for small orders:
the square root has infinite slope at the origin, so the first shares you buy
are the most expensive ones you will ever buy.

## The problem

Measuring δ requires knowing which anonymous trades on the public tape belonged
to the same parent order. That mapping is private - it lives inside the fund that
sent the order. So every serious estimate of δ comes from proprietary data, and
nobody outside those firms can check the work.

[Maitrier, Loeper & Bouchaud (2025)](https://arxiv.org/abs/2503.18199) proposed a
way around this. Assign random synthetic trader IDs to the trades on the public
tape, call each run of same-signed trades belonging to one synthetic trader a
metaorder, and measure impact on those. The parent orders are invented, yet on
EuroStoxx futures and Paris equities the method reproduces the square-root law
over four decades of size, with the right prefactor, the right concave profile
during execution, and the right post-execution decay.

Which raises the question this repo exists to answer:

> Does that method **measure** δ, or does it only ever **confirm** δ = 1/2?

Those are very different tools. If you run it on a market whose true exponent is
0.3, and it hands back 0.5, then it cannot be used to estimate an exponent
anywhere - it can only agree with the value everyone already expects.

That has not been tested against a known answer. The one simulated check that
exists is in the authors'
own [follow-up](https://arxiv.org/abs/2509.05065), and it uses a different proxy
algorithm - one handed the simulator's own size distribution and execution rate -
at a single true exponent of 1/2. The same group also
[permuted real trader IDs](https://arxiv.org/abs/2502.16246) on Tokyo data and
reported that the square root survives it, but that comparison is made by
overlaying the same guide curve on two plots: no exponent is fitted, no interval
is given, and the two panels acknowledge different size ranges. The published
mapping function has never been run against a ground truth.

## The approach

Simulate markets where the true exponent is set by construction and known
exactly. Run the published estimator on the resulting tape as if the labels were
unavailable. Plot what comes back against what went in.

Both outcomes are worth having. If the estimate tracks the truth, the method is
a trustworthy instrument, and the obvious thing to point it at is crypto - where
the full tape is public, free, and complete, so the result is reproducible by
anyone. If it collapses toward 1/2 regardless of the truth, that is a bias in a
published method that people are beginning to build on.

Three independent results already lean toward the second answer, all finding
impact that looks *linear* where it should look concave:
[2503.18199](https://arxiv.org/abs/2503.18199)'s own synthetic-price appendix,
the small-size drift in [2509.05065](https://arxiv.org/abs/2509.05065), and
[Naviglio et al.](https://arxiv.org/abs/2501.17096). That makes the bias a
prediction to test rather than a surprise to hope for.

## What's here

The numerical pipeline is C++20. Python is confined to drawing figures from the
CSV and JSON the binaries write; no fitting or aggregation happens there.

```
include/impact/     types, reconstruct, grouping, measure, estimate, nulls,
                    stylized, sim/, data/
src/                implementations
apps/               one binary per experiment, listed below
tests/              GoogleTest, 96 cases
configs/            YAML, committed next to results so numbers trace to parameters
notes/              reading notes and results, see below
scripts/            figure scripts; they draw, they never compute
results/            every number any figure shows
figures/            the figures themselves
```

Each experiment is its own binary, and each writes the CSV its figures are drawn
from:

| binary | question |
|---|---|
| `run_validation` | oracle against reconstruction across a range of true exponents |
| `run_latent` | does the bias survive a change of market mechanism? |
| `run_identification` | what does the published prefactor-tuning step deliver, and how weakly is the exponent pinned down? |
| `run_psi` | is the bias an artefact of sign-only impact? |
| `run_estimators` | how much of it belongs to the fitting recipe, and to the normalisation window? |
| `run_checks` | nulls, the other two stylized facts, invented identities against permuted real ones |
| `run_methods` | all five published groupings, scored against one known truth |
| `run_binance` | the same methods on a real Binance tape, where nothing can be scored |

Two notes files carry the research, and they are the most useful things in here
right now:

- [notes/method.md](notes/method.md) - the reconstruction algorithm worked out
  against the full text of the paper: the exact definitions, the parameters
  behind every figure, and the four points the paper leaves genuinely
  ambiguous. Two of those are resolved here, one by reading the follow-up and
  one by an argument from the reported metaorder counts.
- [notes/related_work.md](notes/related_work.md) - what already exists, including
  a 2026 paper that grid-searches the same reconstruction parameters on
  Johannesburg equities and finds the settings that fit impact conflict with the
  settings that fit order splitting.

Measurement is deliberately conservative about its own uncertainty. Bootstrap
resampling is over whole trading days rather than individual metaorders, because
metaorders within a day share a price path and resampling them independently
would understate the error bars. `σ` and `V` come from the metaorder's own
session, never a global average.

## Building

```sh
cmake --preset dev          # Debug, warnings as errors
cmake --build --preset dev
ctest --preset dev
```

`release` is the optimised preset for simulation runs. GoogleTest is fetched and
version-pinned at configure time.

## State of the code

Done. Nothing is stubbed: the list of functions that threw rather than returning
plausible zeros is empty, and the real-data layer was the last one off it.

| | |
|---|---|
| propagator simulator with ground-truth metaorders | done |
| impact measurement and the day-block bootstrap estimator | done |
| oracle and reconstruction arms, scored against each other | done |
| latent-order-book simulator, a second mechanism | done |
| execution profile, post-execution decay | done |
| nulls: permuted sides, permuted chronology, random-walk prices | done |
| identity shuffle, four estimators, attenuation correction | done |
| the other three published grouping methods | done |
| intraday normalisation, against an activity profile | done |
| crypto tape from Binance, checksum-verified | done |

## Results

Both arms run on the same simulated tape - one reading the true parent-order
labels, the other seeing only times, signs and sizes.

**The method tracks the truth and multiplies it.** In a propagator market with
equal volumes, so that size is unambiguous, both arms fitted over the same
window: a true exponent of 0.21 is reported as 0.29, 0.43 as 0.73, 0.76 as 1.33.
The estimate is not pinned to 1/2 - it is about 1.75 times too large, and no
confidence interval comes near the truth. Read backwards, a market this method
reports as a square root has a true exponent near 0.31.

**It is not an artefact of one simulator.** A latent order book, where the
square root emerges from consuming locally linear liquidity and δ = 1/2 is
structural rather than a parameter, gives the same picture on the same order
flow: measured truth 0.52, reported 0.62 to 0.75 depending on N.

**The free parameter is not free.** The reported exponent moves from 0.58 at
N = 4 to 0.82 at N = 100 against a truth of 0.43. N is what the paper tunes to
fix the prefactor, so that tuning step chooses the exponent as well - and when
the tuning step is actually carried out, it delivers an exponent 1.05 to 1.37
times the truth, when it can be satisfied at all.

**The pipeline is measuring impact.** Permuting sides, permuting the chronology,
or replacing the price path with a random walk each collapse the measured impact
to within a standard error of zero, against t statistics in the hundreds on the
real tape.

**Normalising on fifteen-minute bins helps, and is not the explanation.** Both
of the papers that work on real tapes de-seasonalise rather than normalising on
whole sessions, so the simulator grew an intraday activity profile and the arm
was run against a flat control. On a profiled tape it cuts the bias from 1.39 to
1.24; on the flat tape it moves nothing, 3.5% across two decades of bin width.
Worth getting right, and not where the bias comes from.

**A good method exists - just not the one everybody uses.** All five published
ways of grouping anonymous flow now read the same tape with the answer known.
Dominant-side runs over short clock bins, from the newest and least cited of
them, come within 5% to 19% of the truth on both mechanisms. The
synthetic-trader-ID mapping is 10% to 97% high. What is missing is a way to tell
which is which without labels: of the two criteria in use, the order-splitting
one selects the worst of the five.

**On a real tape it all looks fine.** Eleven sessions of BTCUSDT, 8.8 million
aggTrades merged into 5.0 million market orders: at the paper's own settings the
method returns δ = 0.488, an interval covering the square root. The simulated
runs say what that is worth - the same procedure reports 0.50 to 0.64 on a
market whose true exponent is 0.40. Across the five methods the answers span a
factor of four, and nothing in the data says which is right.

**Two things cut against the critique, and they are in the abstract rather than
a footnote.** Where impact scales with trade size and sizes are dispersed, the
reconstruction is nearly unbiased. And the exponent is weakly identified rather
than unidentifiable: two markets whose reported exponents agree to within one
error bar differ in truth by at most a factor of 1.20.

**One of the five is built from prose, and it is the unstable one.** 2509.05065
describes its size-informed proxy in a paragraph rather than pseudocode. Two
things that paragraph leaves open - whether its inter-trade threshold is counted
in trades or in clock time, and what becomes of a proxy it closes early - move
that method's reported exponent by more than changing the market does. What
survives either reading is that no setting of it is consistent across the two
mechanisms; the particular numbers rank one reading, and are labelled that way
wherever they appear. Its own §5 is worth reading directly before they are
quoted against it.

Full numbers, every caveat, and what is not established:
[notes/findings.md](notes/findings.md). Reproduce with the binaries in the table
above; redraw the figures with `python scripts/make_figures.py`. The real-data
arm needs the archives first:

```sh
scripts/fetch_binance.sh BTCUSDT 2026-11-01 2026-11-11 spot data/raw
build/release/run_binance data/raw BTCUSDT results
```

No account and no API key - these are static files, and the script checks each
against its published checksum before extracting.
