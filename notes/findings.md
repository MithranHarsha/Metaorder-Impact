# Findings from the simulator

Running record of what the simulated markets actually do. Written as results
land, so the earliest entries are the ones most likely to be revised.

---

## 1. The true exponent is tunable. The study has a ground truth.

This was the main risk hanging over the design, recorded in
[method.md §7](method.md): a tape made of superposed correlated metaorders can
generate square-root impact on its own, so it was possible that the oracle
exponent would sit near one value no matter what the kernel did - in which case
there would be nothing to recover and no study.

It does not happen. The oracle exponent moves monotonically with β and spans
better than a factor of two, stably across seeds:

| β | 1 − β | oracle δ, x = Q/V_D | oracle δ, x = n/trades_D |
|---|---|---|---|
| 0.3 | 0.70 | 0.3631 ± 0.0044 | 0.6304 ± 0.0100 |
| 0.4 | 0.60 | 0.2989 ± 0.0027 | 0.5212 ± 0.0072 |
| 0.5 | 0.50 | 0.2409 ± 0.0017 | 0.4224 ± 0.0044 |
| 0.6 | 0.40 | 0.1911 ± 0.0004 | 0.3363 ± 0.0029 |
| 0.7 | 0.30 | 0.1495 ± 0.0016 | 0.2656 ± 0.0010 |

20 sessions per run, three seeds, 100 day-block bootstrap resamples; spread is
across seeds. The numbers are in `results/oracle_sweep.csv`, from the sweep over
x = Q/V_D against x = n/trades_D; the current `run_validation` reaches the same
conclusion through the equal-volume regime instead (§2a), and the mechanism is
pinned by `OracleRecovery.*` in `tests/test_oracle_recovery.cpp`.

## 2. But the oracle exponent is not 1 − β, and the gap is mostly measurement

`1 − β` is the closed form for one metaorder in a silent market, and the
simulator reproduces it to 1e-13 on a hand-built tape, and to 1e-11 for a
metaorder long enough to cross the blocked transform
(`ClosedForm.*` in `tests/test_propagator.cpp`). On a full tape, measured the way
the square-root law is normally measured, it comes back well below. Three
separate effects, in order of size:

**(a) Volume dispersion against sign-only impact. Roughly halves δ.** With
ψ = 0, a metaorder's impact depends on *how many* child orders it sent, not on
how big they were. But the square-root law is written against `Q/V_D`, a
*volume* ratio. Lognormal volumes therefore scatter a metaorder horizontally
along the x axis without moving its impact at all. That is textbook errors in
variables, and it attenuates the fitted slope toward zero:

One tape, one fit range, two choices of size variable
(`results/oracle_sweep.csv`, β = 0.5, lognormal volumes):

| x variable | oracle δ |
|---|---|
| x = Q/V_D | 0.241 |
| x = n/trades_D | 0.422 |

The count-based fit is untouched - same impacts, same counts - while the
volume-based fit loses almost half its slope. With equal volumes the question
does not arise: `Q ∝ n` exactly, so the two cells are the same fit, and it
returns 0.419 and 0.423 on the two seeds of the same kind of tape
(`results/validation.csv`). That collapse is the clean confirmation, and it is
locked in by
`OracleRecovery.VolumeDispersionAttenuates*`. The two columns are deliberately
not put side by side here: they come from different runs, and comparing fits
taken over different supports is the error this project exists to point at.

**(b) Small-n curvature. Worth about 0.03-0.07.** The closed form
`G0 Σ_{m<n} (l0 + m/φ)^(−β)` approaches `n^(1−β)` only for `n ≫ 1`; at small n
its local slope is shallower. The Pareto child count (µ = 1.5) puts most
metaorders at n of 2 or 3, so the fit is weighted toward the shallow end. This
is why even the count-based column above sits below 1 − β rather than on it.

**(c) Fit range. Recovers 1 − β when the power law is allowed to dominate.**
Restricting to the top decade of `Q/V_D`, where n is large enough that Q is a
faithful proxy for it:

| β | 1 − β | δ over the full range | δ for Q/V_D > 3e-4 |
|---|---|---|---|
| 0.3 | 0.70 | 0.367 [0.361, 0.374] | 0.705 [0.677, 0.732] |
| 0.5 | 0.50 | 0.242 [0.237, 0.247] | 0.470 [0.425, 0.499] |
| 0.7 | 0.30 | 0.149 [0.145, 0.153] | 0.260 [0.177, 0.304] |

So the kernel exponent is recoverable, and the apparent failure in §1's first
column is a property of the measurement, not of the market. The restricted
column keeps only about 8,200 of 345,000 observations, which is why its
intervals are wide and why it is a diagnostic rather than the headline
measurement. Reproduce with `build/release/run_validation`, which writes
`results/oracle_measurement.csv`.

### What this changes

- **Figure 1's x axis is the measured oracle δ, not 1 − β.** This is the
  recommendation already in [method.md §7](method.md), now forced by data rather
  than caution. `1 − β` can appear as an annotation.
- **The reconstruction must be scored under the identical size variable and the
  identical fit range as the oracle**, on the same tape. Any difference in
  either would show up as a bias that is really a comparison error.
- **δ must be reported as a function of the lower cutoff on Q/V_D**, not at one
  range. That was already planned as a robustness check; it is now a headline
  axis.
- **ψ > 0 is no longer just a robustness extra.** With ψ = 0 the model has
  impact that ignores volume while being measured against volume, which is an
  awkward place to test a volume-based law from. It is now run at ψ = 1 as a
  full parallel arm, and the answer matters more than expected: see
  [§10](#10-where-the-bias-goes-away-and-why-that-is-the-weakest-point-in-the-study).

### A sign worth noting

This artefact bends the curve the *opposite* way from the one the literature
reports. Here small `Q/V_D` goes **flat** (δ → 0) because volume dispersion
dominates there. In 2503.18199's Fig. 8, in 2509.05065's small-size drift and in
Naviglio et al., reconstruction at small sizes goes **linear** (δ → 1). Two
artefacts of opposite sign living in the same region of the same plot: on real
data they could partly cancel and look like a clean square root. Disentangling
them is a real task, and it is the same region where the Binance mid-price
substitution bites ([method.md §8 Q5](method.md)).

## 3. The order flow reproduces long memory without being asked to

Lillo-Mike-Farmer predicts that power-law metaorder lengths with tail exponent µ
give trade-sign autocorrelation `C(l) ~ l^(−γ)` with `γ = µ − 1`. At µ = 1.5 the
simulator returns **γ = 0.514** against a predicted 0.5, fitted over lags 4 to
256. Nothing in the construction imposes this; it falls out of the Pareto child
counts. Measured and printed by
`Flow.SignCorrelationDecaysWithTheLilloMikeFarmerExponent`, whose own assertion
is the much looser ±0.2.

That γ ≈ 0.5 also matches what real equity tapes show, and it is the input the
propagator's own `β = (1−γ)/2` relation needs, so the simulated market is
self-consistent with the theory it is built from.

## 4. Child orders need a Poisson schedule, not a metronome

Spacing child orders at exact `1/(φ · trade_rate)` intervals drops lag-1 sign
autocorrelation to 0.004, against 0.065 with exponential gaps. The reason is
that a deterministic gap has to contain *zero* Poisson arrivals from everybody
else for a metaorder to trade twice in a row, and `exp(−(1−φ)/φ)` is tiny.
Real tapes are nowhere near that quiet at lag 1.

Both schedules are kept: `ChildSchedule::Poisson` is the default because it is
realistic, and `ChildSchedule::Deterministic` is the idealisation the closed form
assumes, which makes it the right setting for validating the price machinery.

## 5. Performance

Single-threaded throughout, on an M-series laptop. Measured on the two heaviest
stages of `scripts/reproduce.sh`, which is what anyone can repeat:

| stage | wall time | peak RSS |
|---|---|---|
| `run_validation 40 150` (28 tapes of 3.46M trades, plus the sweeps) | 32 s | 750 MB |
| `run_latent 300 150` (300 sessions, both mechanisms on one flow) | 15.7 s | 200 MB |

Both rows are the arguments `scripts/reproduce.sh` uses, which is the point of
quoting them: an earlier version of this table gave 4.3 s and 54 MB for the
latent stage, which is what the binary does at its *default* 100 sessions. That
is the same trap the reproduce script exists to close, and it caught this table
too. The wall times are on an otherwise idle machine and are the softer of the
two columns - the same validation stage takes about 50 s when something else is
using the cores. Peak RSS is reproducible to a couple of percent.

The price path is an overlap-add FFT convolution against the truncated kernel,
so cost is O(N log L) and the working set follows the kernel rather than the
tape. A one-off stress run during development reached 25.8M trades in a single
tape at about 2.6 GB, which is the scale the design was aimed at; that run is
not one of the committed stages, so the table above is what is reproducible.

Memory is the binding constraint, not time: the tape itself is 40 bytes a trade
and `std::stable_sort` wants a second copy. Beyond ~50M trades it would be worth
sorting an index, or generating sessions independently and streaming them.

---

## 6. The reconstruction does not recover the true exponent, and N sets what it returns

This is the core result so far. Both arms are run on the *same tape*: the oracle
reads the true labels, the reconstruction sees only times, signs and sizes.

With equal volumes, so that `Q ∝ n` and the size variable is unambiguous, both
arms fitted over the identical window of `Q/V_D`:

| β | oracle δ (truth) | reconstructed δ | ratio |
|---|---|---|---|
| 0.2 | 0.759 [0.739, 0.785] | 1.332 [1.308, 1.359] | 1.75 |
| 0.3 | 0.635 [0.620, 0.653] | 1.116 [1.100, 1.132] | 1.76 |
| 0.4 | 0.523 [0.511, 0.537] | 0.916 [0.903, 0.931] | 1.75 |
| 0.5 | 0.423 [0.412, 0.435] | 0.730 [0.720, 0.741] | 1.73 |
| 0.6 | 0.337 [0.326, 0.347] | 0.567 [0.557, 0.578] | 1.68 |
| 0.7 | 0.267 [0.257, 0.276] | 0.429 [0.418, 0.439] | 1.60 |
| 0.8 | 0.209 [0.199, 0.218] | 0.314 [0.302, 0.323] | 1.50 |

40 sessions, N = 20, homogeneous F, 150 day-block resamples, seed 7; the second
seed reproduces every row inside these intervals. No interval comes close to
covering the truth. This is the default run of `build/release/run_validation`,
and the table is `results/validation.csv` with `matched_window = 1`.

So it is not the first of the two outcomes I expected (the method is validated) and not the
second (it collapses to 1/2). It is a third: **the estimate tracks the truth
monotonically and multiplies it by roughly 1.75.** Read the table backwards and
a market that this method reports as a square root has a true exponent near
0.30; a market with a genuine square root would be reported at about 0.87.

### It is not a fit-range artefact

Reconstructed metaorders average 2.1 child orders and span about one decade of
`Q/V_D`, while oracle metaorders span four. Fitting each over its own range is
therefore not a fair comparison, and the local slope does vary with size. The
table above already fixes both arms to the window `3e-5 < Q/V_D < 2.5e-4`, where
both populations live. Matching the windows made the ratio *more* uniform, not
less - about 1.75 across the top four rows instead of drifting - so the differing
support was not the explanation. It does still fall to 1.50 by β = 0.8, where
the truth is shallowest and the oracle's own slope is smallest.

### N is a knob on the exponent

The paper's central robustness claim is that results depend only weakly on N and
F. For the shape of the curve on real data, that may hold. For the exponent
against a known truth, it does not. Same tape, same window, truth
0.4231 [0.4117, 0.4345]:

| N | homogeneous F | power law F (α=2) |
|---|---|---|
| 4 | 0.576 (×1.36) | 0.561 (×1.32) |
| 10 | 0.665 (×1.57) | 0.614 (×1.45) |
| 20 | 0.730 (×1.73) | 0.652 (×1.54) |
| 40 | 0.779 (×1.84) | 0.673 (×1.59) |
| 100 | 0.817 (×1.93) | 0.693 (×1.64) |

The returned exponent rises monotonically with N and spans 0.58 to 0.82 across
the range the paper itself uses, a swing of about 42%. Power-law frequencies
return consistently less than homogeneous ones at the same N. This sweep stops
at N = 100; `results/identification_grid.csv` carries the same comparison from
N = 2 to N = 400 against its own truth of 0.4397, where it runs from 0.595 to a
peak of 0.900 at N = 300, so the trend is not an artefact of the five values
tabulated here.

This matters more than the size of the bias, because of what the paper does with
N: it tunes N to bring the prefactor Y to about 0.5 ("by fine-tuning the number
of traders, one may recover the correct prefactor"). If N also sets the
exponent, then that tuning step is choosing the exponent at the same time. This
is the same tension Goliath & Gebbie report on Johannesburg data - settings that
fit the impact facts conflict with settings that fit order splitting
([related_work.md §2](related_work.md)) - except that here there is a known truth,
so it is possible to say which answer is wrong.

## 7. The method can look right by accident

With realistic lognormal volumes rather than equal ones, the same comparison at
β = 0.5, with the reconstruction fitted over its own 10th-to-90th percentile of
`Q/V_D` as a practitioner holding only its metaorders would fit it:

| N | homogeneous F | ratio to truth | power law F | ratio |
|---|---|---|---|---|
| 4 | 0.2055 | 0.85 | 0.2058 | 0.85 |
| 10 | 0.2197 | 0.91 | 0.2129 | 0.88 |
| 20 | 0.2362 | 0.98 | 0.2222 | 0.92 |
| 40 | 0.2490 | 1.03 | 0.2288 | 0.95 |
| 100 | 0.2655 | 1.10 | 0.2412 | 1.00 |

Truth 0.2420 [0.2367, 0.2469]: the oracle over its own full support, four
decades of it, which is the best estimate of this market's exponent that the
labels can give. **The ratio sweeps through 1.0 between N = 20 and N = 40**, and
at N = 20 homogeneous the answer is right to 2%, at N = 40 to 3%, and at
N = 100 with power-law frequencies to 0.3%.

The crossing point depends on what "the truth" is taken to be, and that is worth
stating rather than hiding. Fit the *oracle* over its own 10-90 window too and
it returns 0.1956 [0.1866, 0.2049], because its own window reaches down into the
small-`Q` region where §2's attenuation flattens the curve; against that
denominator the same five reconstructions run 1.05 to 1.36 and never dip below
the truth. So the accident is real under the natural reading - compare a
practitioner's one-decade fit against the best label-based estimate of the
market - and it disappears under a strict like-for-like reading where both arms
are handicapped the same way. Either way the number the method returns is set by
`N` and not by the market. Both rows are in `results/validation.csv`
(`matched_window = 0`) and `results/oracle_measurement.csv`.

That agreement is a coincidence of two biases of opposite sign cancelling:

- the **grouping bias** of §6, which inflates the exponent and grows with N;
- the **errors-in-variables attenuation** of §2, which deflates it, and bites the
  reconstruction far harder than the oracle because reconstructed metaorders
  span one decade of Q where real ones span four. A narrower range of true size
  means volume noise is a larger share of the variance in `Q`, so more of the
  slope is attenuated away.

The two depend on different things - one on N, the other on the volume
distribution - so their cancellation is not a property of the method. It is a
coincidence that can be walked into or out of by changing a parameter that the
published procedure explicitly tunes for an unrelated reason.

This is the scenario [§2](#2-but-the-oracle-exponent-is-not-1--β-and-the-gap-is-mostly-measurement)
flagged as a worry - two artefacts of opposite sign in the same region of the
same plot, potentially summing to something that looks like a clean square root.
It is now demonstrated rather than suspected.

## 8. The two biases, and why they are better read as a decomposition

§6 and §7 are the same result in two regimes, and the regimes differ by exactly
one thing. Stating it as a decomposition is clearer than stating it as a result
plus a puzzle.

| | direction | grows with | seen alone in |
|---|---|---|---|
| **grouping** | inflates δ | N | equal volumes ([§6](#6-the-reconstruction-does-not-recover-the-true-exponent-and-n-sets-what-it-returns)) |
| **errors in variables** | deflates δ | volume dispersion, narrow support | the oracle arm under lognormal volumes ([§2a](#2-but-the-oracle-exponent-is-not-1--β-and-the-gap-is-mostly-measurement)) |

Equal volumes switch the second term off exactly, because `Q ∝ n` makes the size
variable noiseless. That is why §6's ratio is clean and nearly flat near 1.75: it is
the grouping term on its own. Lognormal volumes switch it back on, it bites the
reconstruction harder than the oracle because reconstructed metaorders span one
decade of `Q` where real ones span four, and the sum of the two is what the
addendum shows changing sign across the range.

So the headline is not "biased by a factor of 1.75" - that number belongs to a
regime with no volume dispersion, which no market has. The headline is: **two
errors of opposite sign, with different and independently controllable causes,
whose sum passes through zero inside the range of `N` the paper itself uses.** A
method whose error changes sign cannot be fixed by a calibration constant and
cannot be sanity-checked by whether its answer looks plausible.

## 9. It is not an artefact of the propagator

This was the open question §8 of the first draft called the critical path, and
it is now closed. Simulator B is a latent order book: impact comes from
consuming locally linear latent liquidity, so `I(Q) = √(2Q/L)` and **δ_true =
1/2 is structural**, not a parameter. The engine reproduces that closed form to
within 2.3% over the whole size range at full participation, widening to 6.1% at
φ = 0.1 where the book has longest to diffuse, with a fitted exponent of 0.4998
to 0.5001 at every participation rate
(`LatentBook.IsolatedMetaorderIsSquareRoot`, which prints all three).

Both simulators draw their order flow from the same generator with the same
seed, so the two tapes have identical times, signs, sizes and true labels and
differ **only** in how that flow is priced. 300 sessions, matched fit window:

| | oracle δ (truth) | reconstructed δ, range over N and F | ratio |
|---|---|---|---|
| decay kernel, β = 0.5 | 0.193 [0.165, 0.225] | 0.217 → 0.269 | 1.12 – 1.39 |
| latent order book | 0.523 [0.473, 0.578] | 0.572 → 0.754 | 1.09 – 1.44 |

Two things to take from it. The latent book's **measured** oracle exponent is
0.523, consistent with its structural 1/2 - unlike Simulator A, where the
measured oracle sits well below `1 − β` for the reasons in §2. And the
reconstruction overstates the exponent by a similar factor on both. A market
with a genuine square root is reported at up to 0.75.

Reproduce with `build/release/run_latent`, which writes `results/latent.csv`.

### A warning that came out of building it

Simulator B took three attempts, and two of the failures are worth recording
because they are the kind of thing that silently produces a wrong number.

- **A single book consumed by two-sided flow does not work at any parameters.**
  Buys eat asks and sells eat bids, so balanced flow hollows out a void around
  the price that grows without bound; pure diffusion refills it only at rate
  `DL`, and `D` has to stay small or a metaorder's own hole is smeared before it
  can produce a square root. Donier's deposition term does not rescue it either:
  bounded voids need `1/ν` below a session while square-root impact needs `1/ν`
  above a metaorder's duration, and the memory length `√(D/ν)` then comes out
  several times smaller than the impact it has to contain. One book per
  metaorder, superposed, is what the analytical treatments do and is what works.
- **The choice of which price a trade prints at moved the fitted exponent from
  0.50 to 0.23** on a market whose exponent is exactly 1/2 by construction. The
  far edge of a consumed void advances with volume executed; its near edge
  refills with elapsed time. A mid-quote averages the two and so mixes a size
  effect with a duration effect. Nothing about the market changed.

## 10. Where the bias goes away, and why that is the weakest point in the study

The ψ = 0 choice - impact depends on how many child orders were sent, not how
big they were - is load-bearing, and running ψ = 1 as a full arm shows how much.
Same tapes, same mapping, ratio of reconstructed to true exponent:

| β | ψ = 0, lognormal | ψ = 1, lognormal | either ψ, equal sizes |
|---|---|---|---|
| 0.2 | 1.61 | 0.97 | 2.04 |
| 0.4 | 1.52 | 0.94 | 1.76 |
| 0.6 | 1.35 | 0.92 | 1.45 |
| 0.8 | 1.12 | 0.92 | 1.22 |

**At ψ = 1 with dispersed sizes the reconstruction is nearly unbiased** - 3% to
8% low, and the intervals nearly cover. That has to be said plainly and up
front, not buried.

Two things stop it from sinking the result, and both need stating with it.
First, at ψ = 1 the measured oracle exponent barely responds to the kernel at
all (0.93 at β = 0.2 down to 0.73 at β = 0.8), so Simulator A at ψ = 1 is a poor
instrument: there is not much truth to track, and tracking it is easy. Second,
Simulator B's impact **does** scale with volume - eating the book is a volume
operation - and the bias is still 1.09 to 1.44 there. So the near-unbiasedness
at ψ = 1 is specific to Simulator A's way of combining a volume-weighted kernel
with a volume-normalised size variable, rather than a general statement that
volume-sensitive impact rescues the method.

The equal-sizes column is identical for ψ = 0 and ψ = 1 to the last digit, which
is the check that the arm is wired correctly: with equal sizes `(v/v̄)^ψ = 1`
whatever ψ is.

Reproduce with `build/release/run_psi`, which writes `results/psi.csv`.

## 11. The nulls

Three ways of destroying structure, each leaving everything else intact. The
quantity reported is the mean impact over the larger half of the fit window in
units of `σ_D`, with its t statistic, rather than a fitted exponent - a log-log
fit on a null can fail outright, and "the fit threw" is a weaker statement than
"the mean impact is zero".

| tape | arm | mean I/σ_D | t |
|---|---|---|---|
| as simulated | oracle | 0.0229 | **182** |
| as simulated | reconstructed | 0.0301 | **296** |
| sides permuted | reconstructed | −0.00002 | −0.2 |
| chronology permuted | reconstructed | −0.0001 | −0.8 |
| prices replaced by a random walk | oracle | 0.0001 | 0.9 |
| prices replaced by a random walk | reconstructed | −0.0001 | −2.8 |

The fitted exponents on the nulls are −2.37 with the sides permuted, −1.79 with
the chronology permuted, and on the random-walk tape 4.28 for the oracle and a
failure to converge for the reconstruction. All four are the correct behaviour:
there is no power law there to find, and a fit that lands on −2.4 or +4.3 with
an interval spanning twenty units is a fit reporting exactly that. Two
qualifications. The random-walk reconstruction is the one null that does not sit
flat on zero - it reaches −2.8 standard errors, so what the nulls show is impact
collapsing by two orders of magnitude in t, not vanishing identically. And the
reconstruction's t statistic on the unpermuted tape is *larger* than the
oracle's: grouping anonymous flow into same-signed runs manufactures a strong
apparent signal, which is precisely why the nulls are needed to show that the
signal on the unpermuted tape is not of the same kind.

## 12. The other two stylized facts

The square-root law is one of three things the reconstruction is claimed to
recover. The other two are the concave profile during execution and the decay
afterwards, and the answer is not "it gets everything wrong".

| | oracle | reconstructed |
|---|---|---|
| execution-profile exponent | 0.41 | 0.71 |
| impact remaining at 4 durations | 0.15 | 0.33 |

The **shape** is recovered: both profiles are concave and both decay. But the
execution-profile exponent is overstated by a factor of 1.74 - the same factor
as the impact law itself in §6. That coherence is worth more than either number
alone: the bias is a single distortion of the size-to-impact relationship
showing up in two measurements of it, not two unrelated errors.

## 13. Inventing identities against permuting real ones

The identity shuffle of 2502.16246 §4.2, run against a known truth. Every
trade's true owner is permuted within its session - a planted metaorder, or
itself if it came from a noise trader - so the number of owners and the
distribution of trades per owner are exactly the ones the market really had.
**It has no free N.** Simulator A, β = 0.5, truth 0.400:

| method | identities | δ | ratio |
|---|---|---|---|
| Algorithm 2 | 4 | 0.544 [0.485, 0.595] | 1.36 |
| Algorithm 2 | 20 | 0.637 [0.581, 0.692] | 1.59 |
| Algorithm 2 | 100 | 0.741 [0.662, 0.802] | 1.85 |
| Algorithm 2 | 44356 | 0.609 [0.048, 0.950] | 1.52 |
| **identity shuffle** | **44356** | **0.787 [0.585, 0.965]** | **1.97** |

The shuffle is not a different method. It is Algorithm 2 with `N` set by the
truth instead of chosen - and on a tape where most trades come from one-off
noise traders, the truth is 44356 identities per session, far beyond any `N`
anyone would pick. At matched `N` the two agree inside their intervals.

This resolves the tension with 2502.16246 §4.2 rather than contradicting it. On
the Tokyo data most trades belong to traders who trade repeatedly, so permuting
real IDs keeps the ownership distribution concentrated and the grouping bias
small. On a tape dominated by one-shot participants the same procedure produces
an enormous effective `N` and the largest bias in the table. Their claim is not
wrong; it is a statement about their ownership distribution, not about
reconstruction in general.

(On the latent-book tape, which has 1200 trades and 782 owners per session, the
shuffle gives 0.486 [0.383, 0.584] against a truth of 0.523 - an interval that
covers. Same procedure, different ownership distribution, different answer.
Which is the point.)

## 14. The published tuning step, carried out

2503.18199 tunes `N` to bring the prefactor `Y` to about 1/2: "by fine-tuning
the number of traders, one may recover the correct prefactor". If `N` also sets
the exponent, that step picks the exponent for an unrelated reason. So: calibrate
the kernel until the **true** `Y` is about 1/2 - which is what it is on real data,
and what makes the criterion testable - then solve for the `N` their criterion
selects, and report the exponent it delivers.

| β | true δ | true Y | N selected | Y there | δ delivered | ratio |
|---|---|---|---|---|---|---|
| 0.3 | 0.593 | 0.68 | 2 | 5.38 | 0.768 [0.699, 0.836] | 1.29 |
| 0.4 | 0.515 | 0.58 | 2 | 4.17 | 0.675 [0.611, 0.743] | 1.31 |
| 0.5 | 0.440 | 0.53 | 4 | 3.60 | 0.599 [0.535, 0.666] | 1.36 |
| 0.6 | 0.370 | 0.51 | 8 | 2.57 | 0.507 [0.445, 0.580] | 1.37 |
| 0.7 | 0.310 | 0.51 | 400 | 1.05 | 0.389 [0.316, 0.473] | 1.26 |
| 0.8 | 0.258 | 0.49 | 131 | 0.52 | 0.272 [0.220, 0.336] | 1.05 |

There is a second finding here that was not expected. **The reconstruction
inflates the prefactor as well.** At the `N` where its `Y` is smallest, the
reconstruction still returns 2 to 8 times the true prefactor for every β up to
0.7, so in a market whose true `Y` is already 1/2 the criterion mostly **cannot
be satisfied at any N** - only at β = 0.8 does `Y` come down far enough to
cross. Where it can be satisfied it delivers an exponent 1.05 times the truth;
at the closest attainable `N` elsewhere, 1.26 to 1.37 times.

Caveat to carry with these numbers: `Y` depends on the `σ_D` convention (here
the intraday range, following eq. 1), and the kernel calibration lands the true
`Y` near 0.5 only to within about 30% at β = 0.2, which is why that row is
omitted.

Reproduce with `build/release/run_identification`, which writes
`results/prefactor_tuning.csv`.

## 15. How weakly the exponent is identified

The strongest form of the claim would be that the true exponent is not a
function of anything anonymous data shows - that two markets with different
truths can produce reconstructed output an analyst could not tell apart. That
is testable, and the honest answer is **partly**.

Two grid cells count as indistinguishable only if they agree on the reported
exponent, the prefactor to within 5%, the distribution of reconstructed sizes
(KS distance under 0.02), the mean child count to within 5%, the mean duration
to within 10% and the metaorder count per session to within 10%. How closely two
reported exponents must agree is a judgement, so the whole curve is reported:

| exponents agree to within | pairs found | widest ratio of true exponents |
|---|---|---|
| 0.25 error bars | 0 | – |
| 0.5 error bars | 0 | – |
| 1 error bar | 5 | 1.20 |
| 1.5 error bars | 13 | 1.20 |
| 2 error bars | 14 | 1.44 |
| 3 error bars | 19 | 1.71 |

So: **the exponent is weakly identified, not unidentifiable.** Anonymous output
that agrees to within one error bar can hide a 1.20× difference in the truth;
within two error bars, 1.44×. There is no pair at all once agreement is required
to half an error bar. The claim that survives is that anonymous reconstruction
constrains the true exponent loosely - not that it carries no information about
it - and the first draft of this section claimed more than that on the strength
of a weaker overlap criterion.

## 16. How much of the bias belongs to the fitting recipe

The published recipe averages impact inside logarithmic bins of `Q/V_D` and
regresses the logs of the bin means. The same observations, fitted four ways,
equal volumes, β = 0.3:

| estimator | oracle δ | reconstructed δ | ratio |
|---|---|---|---|
| binned log-log (the published recipe) | 0.477 | 0.902 | 1.89 |
| binned nonlinear | 0.489 | 0.943 | 1.93 |
| unbinned log-log | 0.552 | 0.795 | 1.44 |
| unbinned nonlinear | 0.507 | 0.959 | 1.89 |

Removing the binning from the log-log fit cuts the apparent bias from 1.89 to
1.44 - **about a quarter of it belongs to the binning, not to the method under
test.** But the unbinned log-log fit is not simply better: it discards every
observation with a non-positive measured impact, which is 20% of the oracle
sample here, and that selection is on the dependent variable. The nonlinear
fits, which keep them, agree with the binned answer. The right statement is that
the bias is robust in sign and in rough size while its magnitude is
estimator-dependent by about 25%, and that no one of these four is the correct
one.

### The attenuation correction, which can be checked here and nowhere else

Mechanism (a) of §2 is an errors-in-variables effect, and its variance is known
rather than argued about, because the simulator set the size distribution: for
`n` children of lognormal size with log standard deviation `s`,
`τ² = E[(e^{s²} − 1)/n]`. Correcting the slope by the reliability ratio is
therefore testable against the attenuation-free count-based fit.

| β | oracle δ, raw | corrected | count-based reference |
|---|---|---|---|
| 0.3 | 0.354 | 0.807 | 0.597 |
| 0.5 | 0.239 | 0.545 | 0.450 |
| 0.7 | 0.160 | 0.364 | 0.323 |

It moves the right way and overshoots by 13% to 35%, which is what the stated
caveat predicts: the classical correction assumes an error independent of the
regressor, while this one is heteroskedastic - its variance falls with `n`.

Two things fall out that are worth more than the correction itself.

- **It has to be computed over the full range, not inside the fit window.**
  Restricting to the matched window truncates the spread of the *true* size
  while leaving the measurement error untouched, which inflates the error's
  share of the remaining variance and drives the reliability ratio negative - a
  correction that divides by it then returns nonsense. Computing `τ²` and
  `Var(log x)` over the whole sample instead is what the code does, and the
  numbers it reports are `τ² = 0.533` against `Var(log x) = 0.950`, so the
  reliability ratio is 0.439 and the correction is usable. The windowed variant
  is not in `results/eiv.csv`, because the code no longer computes it; the point
  is why it must not.
- **For reconstructed metaorders the reliability ratio is 0.04.** They have two
  or three children each, so **96% of the variance in their size variable is
  measurement error**. No correction can rescue a regressor that noisy, and the
  number is a compact way of saying why the reconstructed size variable is
  weak.

## 17. All five published groupings, scored against one truth

Nobody can rank these on real data, because real data has no labels. Here they
read the same tape and the answer is known. Ratio of reported to true exponent,
over a shared size window, on both mechanisms:

| method | settings | decay kernel | latent book |
|---|---|---|---|
| dominant-side runs | 15 s bins | **0.93** | **1.05** |
| dominant-side runs | 5 s bins | **1.08** | **1.19** |
| identity shuffle | N from the truth | 1.97 | 1.09 |
| synthetic trader IDs | N = 20, equal rates | 1.59 | 1.47 |
| synthetic trader IDs | N = 100, equal rates | 1.85 | 1.12 |
| size-informed proxy | true size law, C/φ = 4 (as published) | 0.62 | 1.68 |
| size-informed proxy | true size law, threshold disabled | −0.08 | 2.06 |

Truths: 0.400 for the kernel market, 0.500 for the latent book.

**The best method in the literature is the newest and least cited one.**
Dominant-side runs over short clock bins (2606.24019) come within 5% to 19% of
the truth on both mechanisms - far better than the synthetic-trader-ID mapping
everything else here has been about. That is a constructive result and it
should be said as loudly as the critical ones.

Two further things fall out.

**The size-informed proxy is the least stable of the five.** At the threshold
its own paper specifies it returns 0.62 on one mechanism and 1.68 on the other:
38% low here, 68% high there, a factor of 2.7 apart from the same code with
the same settings. Handing it the market's true size law barely helps - swapping
µ = 1.5 for a wrong µ = 1.0 moves it less than the threshold does. Its own paper
reports that it works, and on their generator it presumably does; it does not
transport.

**Checked against their §5, which settles one ambiguity and confirms another.**
This note previously flagged two things their description leaves open. Reading
2509.05065 §5 and its Algorithm 2 directly resolves the first and shows the
second is genuinely unresolved *in their paper* rather than in my reading.

- **Resolved: an early-closed proxy is kept.** When the gap breaks the
  threshold the loop stops, the trades already assigned keep their proxy ID,
  and the next unassigned trade starts a new one. Nothing is discarded. That is
  what this code does, so no judgement call was involved.
- **Still open, and open in the source: what the threshold means.** They set
  `C = 4φ` and compare the observed gap against `C/φ`, which is 4 and is not a
  time. The paper does not reconcile the two, and `s_max` for the size draw is
  never given either.

The row labelled `C/φ = 4` is the literal reading of what they write, and it is
the one that should be quoted against them: 0.62 and 1.68. **The negative
exponent belongs to the variant with the threshold switched off, which is not
their specification**, and earlier drafts of this note led with it. That was
wrong and is corrected here and in §22. What survives either reading is that no
setting of this method is consistent across the two mechanisms, which is the
claim §18 leans on. The other four methods are specified tightly enough in their
own papers to implement without a judgement call.

**Bin width is a free parameter that the method does not admit to having.**
Dominant-side runs are excellent at 5-15 s and fall apart by 30 s, and at 60 s
and beyond the objects they produce are not metaorders at all - a single run
swallows a large share of the session, and its sizes miss the window the other
methods live in by one to two decades. Those rows are recorded as not
comparable rather than fitted over their own support, which would be the
comparison error this whole project exists to avoid.

## 18. Which tuning criterion misleads, which Goliath & Gebbie could not say

They grid-search reconstruction settings on 239 JSE stocks and score each
against metaorder impact stylised facts and against the Lillo-Mike-Farmer
relation. Settings that minimise the impact error give a poor LMF fit; settings
that minimise the LMF discrepancy recover the relation, but, as their v2 puts
it, that "establishes compatibility within the reconstruction class rather than
an independent test". Their conclusion is that recovering aggregate impact
stylised facts alone is insufficient to identify LMF-consistent order
splitting. They do not say which criterion to trust, because on real data
nothing tells them. Both criteria are label-free, so both can be applied here -
and here the truth is known.

(Checked against arXiv:2602.19590v2, revised 3 September 2026. The earlier
duplicate submission at 2608.30999 was withdrawn as an accident and should not
be cited.)

The impact criterion is "does it look like a square root with a prefactor near
1/2"; the splitting criterion is "does the Lillo-Mike-Farmer relation γ = µ − 1
hold between the sign autocorrelation and the reconstructed size tail".

| market | criterion | it selects | exponent delivered | ratio to truth |
|---|---|---|---|---|
| decay kernel | impact facts | size proxy, wrong µ, tight gap | 0.263 | 0.66 |
| decay kernel | order splitting | size proxy, true µ, no gap | −0.033 | **−0.08** |
| latent book | impact facts | dominant runs, 15 s | 0.524 | **1.05** |
| latent book | order splitting | size proxy, wrong µ, no gap | 0.977 | 1.95 |

One caveat on reading the table: on both mechanisms the splitting criterion
lands on the size proxy with its threshold switched off, which §17 now records
as a variant rather than that paper's own specification. The criterion is still
choosing the worst member of the ladder it was given, which is the point; it is
not choosing the published algorithm.

**The order-splitting criterion is the one that misleads**, and badly: on both
mechanisms it selects the size-informed proxy at settings that return an
exponent with the wrong sign or twice the truth. The impact criterion is
better - it finds the least biased method outright on the latent book - but it
is not reliable either, because it is driven partly by the prefactor and on the
kernel market that pulls it to a setting giving 0.66× the truth.

So the tension is real, it is reproduced outside Johannesburg and outside real
data, and the answer is that the splitting criterion is the one to distrust.
What neither criterion does is find the right answer consistently, which is the
general point: **no label-free criterion in use reliably selects the least
biased method, even though one of the five is reliably good.**

## 19. The normalisation window is not where the bias lives

2502.16246 and 2606.24019 both normalise on roughly fifteen-minute bins rather
than on whole sessions, because real volume is several times higher at the ends
of a session than in the middle. Running that as an arm needed the simulator to
have an intraday profile at all - on a flat tape there is nothing to remove, and
reporting a null result from one would have been misleading. So the flow
generator gained an activity profile, modulated as `1 + A cos(2πu)` through each
session with the mean rate exactly preserved, and the arm is run on a flat tape
as the control and a profiled one as the test.

β = 0.5, lognormal sizes, ratio of reported to true exponent:

| bin | flat tape (control) | realistic profile |
|---|---|---|
| whole session | 1.442 | 1.390 |
| 6 hours | 1.428 | 1.276 |
| 90 minutes | 1.400 | 1.263 |
| 15 minutes | 1.391 | **1.239** |

On the flat tape, binning does essentially nothing - 3.5% over two decades of
bin width - which is the control working: the binning itself is not what moves
the answer. On the profiled tape it cuts the bias by 11%, and the *truth* itself
moves from 0.173 to 0.204, because a session-wide normaliser adds spurious
variance to the size variable when activity varies through the day.

So de-seasonalising is worth doing and is not an explanation. It recovers about
a third of the gap between the daily measurement and the truth, and leaves the
reconstruction biased by 24%.

## 20. A real tape, where none of this can be checked

Eleven sessions of BTCUSDT from the public Binance archives: 8,848,565
aggTrades merged into 5,003,226 market orders. Archives are checksum-verified
before extraction, the timestamp unit is read off the magnitude rather than
assumed (these are microseconds - the spot feed switched from milliseconds
during 2025), and a taker sweeping several levels is merged back into the one
market order it was.

Each method over the sizes it actually produces, which is what a practitioner
using it alone would publish:

| method | settings | δ |
|---|---|---|
| synthetic trader IDs | N = 20, equal rates (the paper's own) | **0.488 [0.389, 0.572]** |
| synthetic trader IDs | N = 100, equal rates | 0.418 [0.368, 0.473] |
| synthetic trader IDs | N = 4, equal rates | 0.590 [0.392, 0.789] |
| dominant-side runs | 5 s bins | 0.507 [0.407, 0.644] |
| dominant-side runs | 60 s bins | 0.722 [0.653, 0.820] |
| size-informed proxy | C/φ = 4, as published | 1.505 [0.894, 1.895] |

**At the paper's own settings the method lands on the square root: 0.488, with
an interval that covers 1/2 comfortably.** On real data that reads as a
confirmation. The simulated runs say what it is worth: over the shared window
the same mapping reports 0.54 to 0.74 on a market whose true exponent is 0.40,
and 0.56 to 0.73 on one whose true exponent is 0.50, across the N and F run
here ([§17](#17-all-five-published-groupings-scored-against-one-truth)). The
real tape's own-window 0.488 is 0.597 over the shared window, inside both of
those ranges. So the reading is not that the real number came out low; it is
that this method returns something near 1/2 whichever market it is pointed at.
Agreement with the square root is what it does, and it is not evidence about
the market.

The spread across methods is a factor of 3.6 over the rows above, 0.42 to 1.51,
and 4.1 over every setting in `results/real_table.csv`, 0.37 to 1.51. Each is
internally consistent over its own sizes. Nobody looking only at this table can
say which is right. That is the whole case for the simulated half of the study,
stated in one table of real numbers.

## 21. What this does and does not establish

Stated conservatively, because the temptation to overclaim here is large.

**Supported.**

1. The published synthetic-trader-ID reconstruction returns an exponent that is
   biased upward, tracks the truth monotonically rather than collapsing onto
   1/2, and depends materially on the free parameter `N`.
2. It is not a property of one simulator. The same bias appears where impact is
   imposed through a decay kernel and where it emerges from latent liquidity, on
   the same order flow, with the latent book's exponent fixed at 1/2 by
   construction.
3. Following the published prefactor-tuning step delivers an exponent 1.05 to
   1.37 times the truth, and in a market whose true prefactor is already 1/2 the
   criterion usually cannot be satisfied at all.
4. The pipeline is measuring impact: all three nulls collapse it, and the real
   tape returns t statistics in the hundreds.
5. The concave execution profile is recovered in shape but its exponent is
   overstated by the same factor as the impact law.
6. The identity shuffle is Algorithm 2 with `N` taken from the truth, and its
   answer depends on the ownership distribution of the tape it is run on.

**Not supported, and the limits matter.**

1. **The bias is not universal.** With impact scaling with trade size and sizes
   dispersed, Simulator A's reconstruction is nearly unbiased ([§10](#10-where-the-bias-goes-away-and-why-that-is-the-weakest-point-in-the-study)).
2. **The exponent is weakly identified, not unidentifiable.** One error bar of
   agreement hides at most a 1.20× difference in the truth ([§15](#15-how-weakly-the-exponent-is-identified)).
3. **A quarter of the apparent bias is the binning**, and the magnitude is
   estimator-dependent by about 25% ([§16](#16-how-much-of-the-bias-belongs-to-the-fitting-recipe)).
4. **The real tape settles nothing, by construction.** Eleven sessions of
   BTCUSDT are measured in [§20](#20-a-real-tape-where-none-of-this-can-be-checked),
   and the methods there disagree by a factor of four with no way to say which
   is right. That is a demonstration of the problem, not a measurement of the
   exponent, and it must not be quoted as one.
5. **One asset, eleven sessions, one venue.** The real-data arm is BTCUSDT spot
   over a fortnight. Nothing here speaks to equities, to thin pairs, or to
   whether the same spread of answers appears elsewhere.
6. **Simulator A's intraday profile is a cosine.** Real activity is not, and the
   de-seasonalising arm of [§19](#19-the-normalisation-window-is-not-where-the-bias-lives)
   is only as realistic as that shape.
7. **One of the five methods has an ambiguity in its own specification.**
   2509.05065 sets the size proxy's threshold as `C = 4φ` and then compares
   against `C/φ`, which is 4 and is not a time; `s_max` for the size draw is
   never given. The row quoted against them is the literal reading, `C/φ = 4`,
   which returns 0.62 and 1.68. The variant with the threshold disabled returns
   a negative exponent, and is not their specification. Checked against their
   §5; the separate question of whether an early-closed proxy is kept is
   settled there, and this implementation matches it.

**What changed in this revision.** Two limitations came off the list. All five
published groupings are now implemented and scored against the same known truth
([§17](#17-all-five-published-groupings-scored-against-one-truth)), which turned
up the most useful result in the project - dominant-side runs over short bins
are within 5-19% of the truth on both mechanisms, far better than the method
this study set out to examine. And the real-data arm exists
([§20](#20-a-real-tape-where-none-of-this-can-be-checked)), where the published
method at its published settings returns 0.488 and would read as a
confirmation.

The honest headline: *the method reproduces the square-root law without
measuring the exponent. The parameter its authors tune to fix the prefactor also
sets the exponent, the error changes sign depending on how impact relates to
trade size, and a market with a genuine square root is reported at up to 0.75.
On a real BTCUSDT tape it returns 0.488, which is what it would return either
way.*

And the constructive half, which is newer and matters as much: *of the five
published ways of grouping anonymous flow, dominant-side runs over short clock
bins recover the true exponent to within 5-19% on both market mechanisms. A good
method exists. What does not exist is a label-free criterion that reliably picks
it - the one the literature uses for this, the order-splitting relation, selects
the worst of the five.*

### Addendum: the error changes sign

Re-running both stages with two seeds reproduces everything above to within the
intervals. The lognormal regime adds one more wrinkle. At fixed N = 20,
homogeneous F, over the matched window, the ratio of reconstructed to true
exponent falls monotonically as the true exponent falls:

| β | oracle δ | reconstructed δ | ratio |
|---|---|---|---|
| 0.2 | 0.550 | 0.626 | 1.14 |
| 0.3 | 0.460 | 0.518 | 1.13 |
| 0.4 | 0.379 | 0.418 | 1.10 |
| 0.5 | 0.305 | 0.328 | 1.07 |
| 0.6 | 0.242 | 0.251 | 1.04 |
| 0.7 | 0.190 | 0.187 | 0.99 |
| 0.8 | 0.147 | 0.135 | 0.92 |

So in the realistic regime the method is not uniformly biased in one direction.
It over-estimates steep exponents, under-estimates shallow ones, and passes
through exactly right somewhere between β = 0.6 and β = 0.7, at a point that
depends on N, on F and on the volume distribution. The second seed puts the
crossing in the same place, with ratios of 1.12 at β = 0.2 and 0.90 at β = 0.8
against 1.14 and 0.92 here. A method whose error changes sign across the range
cannot be corrected by a single calibration factor, and cannot be
sanity-checked by whether its answer looks plausible.

The effect is milder than an earlier draft of this section reported, which had
the ratio reaching 0.84 by β = 0.8 rather than 0.92. Those numbers came from a
25-session run that was later replaced by the 40-session default; the sign
change survives the correction, the magnitude is smaller.

Reproduce all of this with `build/release/run_validation`, which writes
`results/validation.csv`, `results/validation.json` and the binned curves.

---

## 22. The ranking across twenty markets, and a method that only looks good once

Everything above §21 is measured on one market per mechanism. The intervals
come from a day-block bootstrap, which resamples trading days *inside* that one
realisation. That says how precisely the exponent is pinned down on the tape
that exists; it does not say how much the answer would move if the market had
come out differently. For a ranking of methods, the second question is the one
a reader actually asks, and nothing here had answered it.

So the whole five-method comparison now runs on twenty independently seeded
markets per mechanism. Ratio of reported to true exponent, ranked by root mean
square distance from the truth across markets:

**Decay kernel. True exponent 0.3825 ± 0.0281 across the twenty markets.**

| method | settings | rmse | mean | sd | min | max |
|---|---|---|---|---|---|---|
| dominant runs | 5 s bins | **0.090** | 1.084 | 0.032 | 1.033 | 1.177 |
| dominant runs | 15 s bins | **0.146** | 0.891 | 0.100 | 0.665 | 1.037 |
| synthetic IDs | N = 4, homogeneous | 0.336 | 1.333 | 0.044 | 1.270 | 1.454 |
| synthetic IDs | N = 20, homogeneous | 0.571 | 1.569 | 0.055 | 1.482 | 1.739 |
| synthetic IDs | N = 100, homogeneous | 0.839 | 1.835 | 0.075 | 1.637 | 1.979 |
| identity shuffle | N from the truth | 0.992 | 1.962 | 0.250 | 1.545 | 2.518 |
| size proxy | true size law, no gap | 1.160 | −0.157 | 0.083 | −0.313 | 0.031 |
| dominant runs | 30 s bins | 2.649 | 0.977 | 2.718 | −4.400 | 6.908 |

**Latent order book. True exponent 0.4864 ± 0.0206.**

| method | settings | rmse | mean | sd | min | max |
|---|---|---|---|---|---|---|
| identity shuffle | N from the truth | **0.118** | 1.057 | 0.106 | 0.781 | 1.250 |
| dominant runs | 15 s bins | **0.157** | 1.021 | 0.159 | 0.695 | 1.339 |
| dominant runs | 5 s bins | 0.210 | 1.202 | 0.059 | 1.090 | 1.318 |
| synthetic IDs | N = 100, homogeneous | 0.248 | 1.231 | 0.092 | 1.064 | 1.429 |
| synthetic IDs | N = 10, homogeneous | 0.480 | 1.473 | 0.078 | 1.370 | 1.645 |
| size proxy | true size law, no gap | 1.314 | 2.302 | 0.185 | 2.046 | 2.739 |
| dominant runs | 30 s bins | 1.493 | 1.070 | 1.530 | −1.217 | 5.441 |

Four things come out of this, and one of them could not have come out of a
single market at all.

**The ranking survives.** Dominant-side runs over short bins are first and
second on the kernel market and second and third on the latent book, and the
synthetic-trader-ID mapping never gets below 0.248 on either. Comparing the
winner with the best synthetic-ID setting on each mechanism, the gap in mean
ratio is 0.249 on the kernel market and 0.210 on the latent book - 5.7 and 1.3
seed-to-seed standard deviations, or 21 and 5 standard errors of the difference
over twenty markets. So it is not the luck of one tape, and the margin is
comfortable on the kernel market and merely clear on the latent book. §17's
conclusion stands, now with twenty markets behind it instead of one.

**A method that looks excellent on one market is useless.** Dominant-side runs
over 30 s bins return a mean ratio of 0.977 on the kernel market: on a single
tape that is the best number in the table, better than the 5 s bins that
actually win. Across twenty markets its standard deviation is 2.718 and its
range runs from −4.4 to 6.9. It is not an estimator; it is a coin toss centred
near the right answer. **This is the argument for the sweep in one row.** A
single-market study ranking by closeness to the truth would have crowned it,
and ranking by mean alone still does, which is why the table is ordered by root
mean square error instead: squared error charges for variance, and the mean on
its own rewards a method for being wrong in both directions equally often.

**The direction of the N-dependence is mechanism-dependent.** On the kernel
market the reported exponent climbs with N, monotonically over the five
settings, so N = 4 is the least bad and N = 100 the worst. On the latent book it
falls, so N = 100 is the least bad and N = 10 the worst - not quite monotonically
there, since the mean ratio rises from 1.454 at N = 4 to 1.473 at N = 10 before
falling to 1.231. The two trends point opposite ways. Tuning N
on one market and carrying it to another is therefore not conservative: it can
move the answer the wrong way by as much as tuning it correctly moves it the
right way. This sharpens §6, which could only say that N sets the exponent.

**The size proxy is stably wrong at the threshold its paper specifies.** At
`C/φ = 4`, the literal reading of 2509.05065 §5, it returns 0.564 ± 0.040 on
the kernel market and 1.661 ± 0.076 on the latent book: a factor of three apart
across mechanisms, tight within each, and nowhere near the truth in either.
With the threshold switched off - a variant, not their specification - it goes
to −0.157 ± 0.083 and never rises above +0.03, so the negative exponent is not
a fluke of one seed either. But the number to quote against that paper is 0.56
against 1.66, not the negative one.

One honest limitation of the sweep itself: it runs with `n_boot = 0`, so the
per-market exponents carry no within-market interval. That is deliberate.
Mixing the two sources of uncertainty into one number would hide which is which,
and the within-market intervals are already in §17. What is reported here is
only the spread across markets.

Note also the first line of each table. The *true* exponent varies by 7% across
kernel markets and 4% across latent books, purely from the seed. Any study
measuring an exponent on one simulated market, this one included up to §21,
carries that much irreducible uncertainty before any estimator is applied.

Reproduce with `build/release/run_seeds 20 40 0`, which writes
`results/seed_sweep.csv` (every market, every method) and
`results/seed_summary.csv` (the spreads above).
