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

That has not been tested. The one simulated check that exists is in the authors'
own [follow-up](https://arxiv.org/abs/2509.05065), and it uses a different proxy
algorithm - one handed the simulator's own size distribution and execution rate -
at a single true exponent of 1/2. The published mapping function has never been
run against a known ground truth.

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
include/impact/     types, reconstruct, measure, estimate, sim/, data/
src/                implementations
apps/               run_validation, run_binance
tests/              GoogleTest
configs/            YAML, committed next to results so numbers trace to parameters
notes/              reading notes, see below
scripts/            figure scripts
```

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

Early. The research notes are done and the skeleton builds and tests clean, but
the simulator is the piece being written now. Functions that aren't implemented
throw rather than returning plausible zeros, and the two entry points exit
non-zero, so nothing in here can quietly look finished when it isn't.

| | |
|---|---|
| reading notes, verified against the paper | done |
| C++ skeleton, build, test harness | done |
| propagator simulator with ground-truth metaorders | done |
| impact measurement and the day-block bootstrap estimator | done |
| oracle arm: the exponent the true labels give | done |
| reconstruction arm: the exponent an anonymous tape gives | done |
| latent-order-book simulator, to test a second mechanism | next |
| execution profile, decay, and the paper's sanity checks | then |
| crypto tape from Binance | after that |

## First result

Both arms now run on the same simulated tape - one reading the true parent-order
labels, the other seeing only times, signs and sizes. In a propagator market
with equal volumes, so that size is unambiguous, and with both arms fitted over
the same window:

| true δ | reconstructed δ |
|---|---|
| 0.76 | 1.33 |
| 0.64 | 1.13 |
| 0.52 | 0.93 |
| 0.43 | 0.73 |
| 0.34 | 0.56 |
| 0.27 | 0.41 |
| 0.21 | 0.29 |

The estimate tracks the truth, so it is not pinned to 1/2 - but it is about 1.75
times too large, and no confidence interval comes near the truth. Read backwards:
a market this method reports as a square root has a true exponent near 0.31.

Worse for the method's own robustness claim, the answer depends on N, the number
of synthetic traders - 0.59 at N=4 rising to 0.85 at N=100 against a truth of
0.43. N is the parameter the paper tunes to fix the prefactor, so that tuning
step also sets the exponent.

With realistic lognormal volumes the two arms agree closely, which looks like a
validation and is not: it is an upward grouping bias cancelling a downward
errors-in-variables attenuation, and the cancellation moves with N, with F and
with the volume distribution. The error changes sign across the range.

**This is one market mechanism.** Impact here is imposed through a decay kernel.
Whether the bias belongs to the method or to this way of generating impact needs
a second simulator where the square root emerges from liquidity instead - which
is why that is the next thing to build, rather than a robustness extra.

Full numbers, caveats and what is not yet established: [notes/findings.md](notes/findings.md).
Reproduce with `build/release/run_validation`.
