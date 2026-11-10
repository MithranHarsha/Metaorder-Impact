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
| 0.3 | 0.70 | 0.363 ± 0.004 | 0.628 ± 0.008 |
| 0.4 | 0.60 | 0.299 ± 0.003 | 0.521 ± 0.007 |
| 0.5 | 0.50 | 0.241 ± 0.003 | 0.421 ± 0.005 |
| 0.6 | 0.40 | 0.191 ± 0.002 | 0.336 ± 0.004 |
| 0.7 | 0.30 | 0.149 ± 0.002 | 0.266 ± 0.002 |

20 sessions per run, three seeds, 200 day-block bootstrap resamples; spread is
across seeds. The numbers are in `results/oracle_sweep.csv`, from the sweep over
x = Q/V_D against x = n/trades_D; the current `run_validation` reaches the same
conclusion through the equal-volume regime instead (§2a), and the mechanism is
pinned by `OracleRecovery.*` in `tests/test_oracle_recovery.cpp`.

## 2. But the oracle exponent is not 1 − β, and the gap is mostly measurement

`1 − β` is the closed form for one metaorder in a silent market, and the
simulator reproduces it to 1e-13 on a hand-built tape
(`ClosedForm.*` in `tests/test_propagator.cpp`). On a full tape, measured the way
the square-root law is normally measured, it comes back well below. Three
separate effects, in order of size:

**(a) Volume dispersion against sign-only impact. Roughly halves δ.** With
ψ = 0, a metaorder's impact depends on *how many* child orders it sent, not on
how big they were. But the square-root law is written against `Q/V_D`, a
*volume* ratio. Lognormal volumes therefore scatter a metaorder horizontally
along the x axis without moving its impact at all. That is textbook errors in
variables, and it attenuates the fitted slope toward zero:

| | δ with equal volumes | δ with lognormal volumes (σ=1) |
|---|---|---|
| x = Q/V_D | 0.430 | 0.243 |
| x = n/trades_D | 0.430 | 0.430 |

The count-based fit is untouched - same impacts, same counts - while the
volume-based fit loses almost half its slope. Equal volumes make `Q ∝ n`
exactly, and the two columns collapse onto each other, which is the clean
confirmation. Locked in by `OracleRecovery.VolumeDispersionAttenuates*`.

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
| 0.3 | 0.70 | 0.365 | 0.694 [0.663, 0.720] |
| 0.5 | 0.50 | 0.243 | 0.469 [0.434, 0.499] |
| 0.7 | 0.30 | 0.152 | 0.257 [0.221, 0.314] |

So the kernel exponent is recoverable, and the apparent failure in §1's first
column is a property of the measurement, not of the market.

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
  awkward place to test a volume-based law from. Worth running the study at
  ψ = 1 as a parallel arm - early numbers there give δ of 0.81 / 0.70 / 0.62 for
  β of 0.3 / 0.5 / 0.7, a much flatter response to the kernel, which needs
  understanding before it is used.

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
simulator returns γ ≈ 0.54 against a predicted 0.5, fitted over lags 4 to 256.
Nothing in the construction imposes this; it falls out of the Pareto child
counts. Tested in `Flow.SignCorrelationDecaysWithTheLilloMikeFarmerExponent`.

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

25.8M trades in 5.3 s at 2.6 GB peak, single-threaded, on an M-series laptop.
The price path is an overlap-add FFT convolution against the truncated kernel,
so cost is O(N log L) and the working set follows the kernel rather than the
tape. The target was tens of millions of trades in minutes.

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
| 0.2 | 0.759 [0.739, 0.785] | 1.332 [1.308, 1.359] | 1.76 |
| 0.3 | 0.635 [0.620, 0.653] | 1.116 [1.100, 1.132] | 1.76 |
| 0.4 | 0.523 [0.511, 0.537] | 0.916 [0.903, 0.931] | 1.75 |
| 0.5 | 0.423 [0.412, 0.435] | 0.730 [0.720, 0.741] | 1.73 |
| 0.6 | 0.338 [0.326, 0.347] | 0.567 [0.557, 0.579] | 1.68 |
| 0.7 | 0.267 [0.257, 0.276] | 0.429 [0.418, 0.439] | 1.61 |
| 0.8 | 0.209 [0.199, 0.218] | 0.314 [0.302, 0.323] | 1.50 |

40 sessions, N = 20, homogeneous F, 150 day-block resamples. No interval comes
close to covering the truth.

So it is not the plan's first outcome (the method is validated) and not the
second (it collapses to 1/2). It is a third: **the estimate tracks the truth
monotonically and multiplies it by roughly 1.75.** Read the table backwards and
a market that this method reports as a square root has a true exponent near
0.31; a market with a genuine square root would be reported at about 0.85.

### It is not a fit-range artefact

Reconstructed metaorders average 2.1 child orders and span about one decade of
`Q/V_D`, while oracle metaorders span four. Fitting each over its own range is
therefore not a fair comparison, and the local slope does vary with size. The
table above already fixes both arms to the window `3e-5 < Q/V_D < 2.5e-4`, where
both populations live. Matching the windows made the ratio *more* uniform, not
less - 1.75 across the top five rows instead of drifting - so the differing
support was not the explanation.

### N is a knob on the exponent

The paper's central robustness claim is that results depend only weakly on N and
F. For the shape of the curve on real data, that may hold. For the exponent
against a known truth, it does not. Same tape, truth 0.4231 [0.4113, 0.4335]:

| N | homogeneous F | power law F (α=2) |
|---|---|---|
| 4 | 0.576 (×1.36) | 0.561 (×1.33) |
| 10 | 0.665 (×1.57) | 0.614 (×1.45) |
| 20 | 0.730 (×1.73) | 0.652 (×1.54) |
| 40 | 0.779 (×1.84) | 0.673 (×1.59) |
| 100 | 0.817 (×1.93) | 0.693 (×1.64) |
| 400 | 0.798 (×1.89) | 0.774 (×1.83) |

The returned exponent rises monotonically with N and spans 0.56 to 0.82 across
the range the paper itself uses, a swing of about 45%. Power-law frequencies
return consistently less than homogeneous ones at the same N. Raising the
minimum child-order count pushes it further up still (0.73 at n ≥ 2, 0.767 at
n ≥ 5, 0.875 at n ≥ 10).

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
β = 0.5, each arm fitted over its own range as a practitioner would:

| N | homogeneous F | ratio to truth | power law F | ratio |
|---|---|---|---|---|
| 4 | 0.1950 | 0.82 | 0.1956 | 0.82 |
| 10 | 0.2092 | 0.87 | 0.2029 | 0.85 |
| 20 | 0.2211 | 0.92 | 0.2119 | 0.89 |
| 40 | 0.2337 | 0.98 | 0.2170 | 0.91 |
| 100 | 0.2460 | 1.03 | 0.2242 | 0.94 |

Truth 0.2394 [0.2348, 0.2429]. The ratio sweeps through 1.0 between N = 40 and
N = 100, and at N = 40 homogeneous the answer is right to 2%.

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

## 8. What this does and does not establish

Stated conservatively, because the temptation to overclaim here is large.

**Supported.** In a propagator market with planted metaorders, the published
synthetic-trader-ID reconstruction returns an exponent that is biased, that
tracks the truth monotonically rather than collapsing onto 1/2, and that depends
materially on the free parameter N. Apparent agreement with the truth is
reachable but parameter-dependent and not identifiable without the labels.

**Not yet supported.**

1. **One market mechanism.** Everything here is Simulator A, where impact is
   imposed through a decay kernel and the exponent comes from `1 − β`. The bias
   could be a property of the method, or an interaction with this particular way
   of generating impact. **Simulator B - the latent order book, where the square
   root emerges from liquidity rather than being imposed - has moved onto the
   critical path.** It is the difference between "the method is biased" and "the
   method is biased in propagator markets", and only the first is worth writing
   up.
2. **The other stylized facts.** The paper also recovers the concave execution
   profile and the post-execution decay. Neither is measured here yet, and a
   method that gets the exponent wrong while getting those right is a different
   story from one that gets everything wrong.
3. **The sanity checks.** Sign shuffle, chronology shuffle and synthetic
   random-walk prices are not run yet on simulated tapes.
4. **Real data.** Nothing here has touched a real tape.

The honest headline, if it survives Simulator B: *the method reproduces the
square-root law without measuring the exponent, and the parameter its authors
tune to fix the prefactor also sets the exponent.*

### Addendum: the error changes sign

Re-running both stages with two seeds reproduces everything above to within the
intervals. The lognormal regime adds one more wrinkle. At fixed N = 20,
homogeneous F, over the matched window, the ratio of reconstructed to true
exponent falls monotonically as the true exponent falls:

| β | oracle δ | reconstructed δ | ratio |
|---|---|---|---|
| 0.2 | 0.555 | 0.627 | 1.13 |
| 0.4 | 0.383 | 0.418 | 1.09 |
| 0.5 | 0.311 | 0.326 | 1.05 |
| 0.6 | 0.248 | 0.247 | 1.00 |
| 0.7 | 0.195 | 0.181 | 0.93 |
| 0.8 | 0.153 | 0.128 | 0.84 |

So in the realistic regime the method is not uniformly biased in one direction.
It over-estimates steep exponents, under-estimates shallow ones, and is exactly
right at one point - here near β = 0.6 - that depends on N, on F and on the
volume distribution. A method whose error changes sign across the range cannot
be corrected by a single calibration factor, and cannot be sanity-checked by
whether its answer looks plausible.

Reproduce all of this with `build/release/run_validation`, which writes
`results/validation.csv`, `results/validation.json` and the binned curves.
