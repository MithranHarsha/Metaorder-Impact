# metaorder-impact

[![build and test](https://github.com/MithranHarsha/Metaorder-Impact/actions/workflows/ci.yml/badge.svg)](https://github.com/MithranHarsha/Metaorder-Impact/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**Does a published method for measuring market impact from public data actually
measure it, or does it only ever confirm the answer everyone expects?**

Build markets whose true answer is known by construction. Run the method on them
blind. Plot what comes back against what went in.

![Reported exponent against true exponent](figures/fig1_recovery.png)

**It tracks the truth and multiplies it by 1.5 to 1.75.** A true exponent of
0.21 comes back as 0.31, 0.42 as 0.73, 0.76 as 1.33. Not pinned to 1/2, and
never close to right. Read backwards: a market this method reports as a square
root has a true exponent near 0.30.

## Why this matters

When a fund buys 500 BTC it doesn't send one order. It slices the position into
hundreds of child trades fed in over hours, and the price moves against it while
it does. How much it moves is the central number in trade execution, and across
forty years of data it follows a square root, `I(Q) ≈ Y·σ·(Q/V)^δ` with δ ≈ 1/2.

Measuring δ means knowing which anonymous trades belonged to the same parent
order. That mapping is private, so every serious estimate comes from proprietary
data and nobody outside those firms can check the work.
[Maitrier, Loeper & Bouchaud (2025)](https://arxiv.org/abs/2503.18199) proposed a
way around it: sprinkle random synthetic trader IDs on the public tape, call each
run of same-signed trades a metaorder, measure impact on those. The parent orders
are invented, yet on real data the square-root law comes back with the right
prefactor, profile and decay.

It had never been run against a known answer. The one simulated check in the
literature uses a different proxy, handed the simulator's own parameters, at a
single true exponent of 1/2 — which can show the method returns 0.5 when the
answer is 0.5, and nothing else.

## Results

| | |
|---|---|
| ![All five groupings against one truth](figures/fig12_methods.png) | **A good method exists, and it is not the one everybody uses.** All five published ways of grouping anonymous flow, scored against the same known truth. Dominant-side runs over short clock bins — the newest and least cited — land within 5% to 19%. The synthetic-trader-ID mapping runs 12% to 85% high. Nobody could rank these before, because real data has no answer key. |
| ![The same comparison on twenty markets](figures/fig15_seed_sweep.png) | **The ranking survives twenty independent markets, and one method is exposed.** The winner beats the best synthetic-ID setting by 21 standard errors on one mechanism and 5 on the other. But dominant-side runs over 30 s bins average 0.977 — the best single number in the table — while ranging from −4.4 to 6.9. A coin toss centred near the truth, which only a sweep can catch. |
| ![The five methods on a real BTCUSDT tape](figures/fig13_real_data.png) | **On a real tape it all looks fine.** At the paper's own settings, δ = 0.488 [0.389, 0.572] on 11 sessions of BTCUSDT — an interval covering the square root. In simulation the same mapping returns 0.54 to 0.74 where the truth is 0.40. Across the five methods the real answers span a factor of four and nothing in the data says which is right. |
| ![One order flow priced two ways](figures/fig7_mechanism.png) | **It is not an artefact of one simulator.** In a latent order book, where δ = 1/2 is structural rather than a parameter, the same order flow gives measured truth 0.52 and reported 0.57 to 0.75. |
| ![Reported exponent against N](figures/fig3_n_dependence.png) | **The free parameter is not free.** Against a truth of 0.42 the reported exponent climbs from 0.58 at N = 4 to 0.82 at N = 100. The paper tunes N to fix the prefactor, so that step is choosing the exponent at the same time. |

<details>
<summary><b>Six more figures: is the pipeline sound, and where does the bias go away?</b></summary>

| | |
|---|---|
| ![Three null tapes](figures/fig5_nulls.png) | **All three nulls collapse it.** Permuting sides, permuting the chronology, and replacing prices with a random walk drop the t statistic on mean impact to 0.2, 0.8 and 2.8, against 182 and 296 on the unpermuted tape. The random-walk arm does not sit exactly on zero, and that is reported rather than rounded away. |
| ![Execution profile and decay](figures/fig6_profiles.png) | **The other two stylized facts come back in shape, not in size.** The concave profile and the partial decay are both recovered, but the profile's concavity is overstated by the same factor as the impact law: 0.41 against 0.71. |
| ![Invented identities against permuted real ones](figures/fig11_identity_shuffle.png) | **Inventing identities is not the same as permuting real ones.** The identity shuffle is the published mapping with N taken from the truth, and its answer depends on the ownership distribution of the tape: 1.97 times the truth on the kernel market, 1.09 on the latent book. |
| ![Where the bias goes away](figures/fig4_psi.png) | **The weakest point in the study.** Where impact scales with trade size and sizes are dispersed, the reconstruction is nearly unbiased — 3% to 8% low. In that regime the measured truth also barely responds to the kernel, and the latent book is volume-sensitive and still biased 1.09 to 1.44. |
| ![Four estimators on one set of observations](figures/fig9_estimators.png) | **About a quarter of the apparent bias is the fitting recipe.** The same observations fitted four ways move the answer by roughly 25%, so the magnitude is estimator-dependent even though the direction is not. |
| ![Normalisation window, with a flat control](figures/fig14_normalisation.png) | **De-seasonalising helps and does not explain it.** On a tape with an intraday profile, fifteen-minute normalisation cuts the bias from 1.39 to 1.24. On a flat control tape it moves nothing, 3.5% across two decades of bin width. |

Three more are in [figures/](figures/): `fig2_impact_curves`, where the
reconstructed law on log-log axes is as clean and as straight as the oracle's,
which is why the bias has survived in the literature; `fig8_tuning`, the
prefactor-tuning step carried out, delivering 1.05 to 1.37 times the truth where
it can be satisfied at all; and `fig10_identifiability`, where one error bar of
agreement hides at most a 1.20× difference in the truth.

</details>

## What this does not establish

- **The bias is not universal.** Where impact scales with trade size and sizes
  are dispersed, the reconstruction is nearly unbiased. That belongs in the
  abstract, not a limitations paragraph.
- **The real tape settles nothing, by construction.** Eleven sessions with no
  labels demonstrates the problem; it does not measure the exponent.
- **Both simulators are mine.** Two mechanisms, but nobody else's generator.
  The strongest remaining objection.
- **One of the five methods is ambiguous in its own specification.** The
  size-informed proxy's threshold is written `C = 4φ` and then applied as
  `C/φ`, which is 4 and is not a time. At the literal reading it returns 0.62
  on one mechanism and 1.68 on the other, which is what should be quoted
  against that paper.

The full list, and everything behind it, is in
[notes/findings.md](notes/findings.md).

## Run it

```sh
cmake --preset release && cmake --build --preset release
scripts/reproduce.sh          # every number, then every figure (~10 min)
```

`reproduce.sh` carries the exact arguments each run was made with, because
several are not the binaries' defaults and a bare run quietly replaces a long
run with a short one. Twenty-seven of the thirty files in `results/` come back
bit for bit; the other three are the real-data table, which needs archives that
are not committed, and two files from an earlier revision that no current binary
writes. If anything else changes, the code changed. Numbers are computed in C++
and written to `results/` before any figure is drawn; the Python scripts draw and
never compute.

<details>
<summary><b>The nine experiments, the layout, and the real-data arm</b></summary>

| binary | question |
|---|---|
| `run_validation` | oracle against reconstruction across a range of true exponents |
| `run_latent` | does the bias survive a change of market mechanism? |
| `run_identification` | what does the prefactor-tuning step deliver, and how weakly is the exponent pinned down? |
| `run_psi` | is the bias an artefact of sign-only impact? |
| `run_estimators` | how much belongs to the fitting recipe and the normalisation window? |
| `run_checks` | nulls, the other two stylized facts, invented identities against permuted real ones |
| `run_methods` | all five published groupings, scored against one known truth |
| `run_seeds` | does that ranking survive twenty independently seeded markets? |
| `run_binance` | the same methods on a real Binance tape, where nothing can be scored |

```
include/impact/   types, reconstruct, grouping, measure, estimate, nulls,
                  stylized, io, sim/ (flow, propagator, latent_book), data/,
                  detail/
src/              implementations
apps/             one binary per experiment, plus study.hpp and methods.hpp
                  shared so two binaries cannot disagree about a method
tests/            GoogleTest, 96 cases in nine files
notes/            the research - findings, method, related work
scripts/          reproduce.sh, fetch_binance.sh, figure scripts
results/          every number the notes and figures quote
figures/          the 15 figures, PNG and PDF
```

Tests: `cmake --preset dev && cmake --build --preset dev && ctest --preset dev`

The real-data arm is the one piece `reproduce.sh` leaves out, since the archives
are large and not committed. The fetch script checksums each one before
extracting, and needs no account and no API key:

```sh
scripts/fetch_binance.sh BTCUSDT 2026-11-01 2026-11-11 spot data/raw
build/release/run_binance data/raw BTCUSDT results
```

**9 binaries · 96 tests · 15 figures · 30 result files · ~7,100 lines of C++ ·
~1,500 lines of research notes.** CI builds and tests on Ubuntu and macOS with
warnings as errors. Numbers quoted in this file were read off the committed
results at the time of writing and are not auto-synced; the CSVs are the source
of truth.

</details>

## The research

Three notes files carry it, and they are the most useful things here:

- [notes/findings.md](notes/findings.md) — all 22 results, their caveats, and an
  explicit list of what is *not* established. The main document.
- [notes/method.md](notes/method.md) — the algorithm worked out against the full
  text of the paper, including the four points it leaves genuinely ambiguous.
- [notes/related_work.md](notes/related_work.md) — what already exists, and what
  is left that is ours.

MIT licensed, see [LICENSE](LICENSE). The Binance archives are Binance's own and
are not redistributed here.
