# Method notes: Maitrier, Loeper & Bouchaud (2025), arXiv:2503.18199v2

**Status: verified against the full text** (main text + appendix, v2 of 5 Apr 2025,
read via the arXiv HTML rendering). Every parameter below is quoted from the paper
rather than inferred from the abstract. Where the paper does not specify something,
it says so explicitly and the choice is ours - those are collected in §8.

Companion: [related_work.md](related_work.md) - the novelty check, which changes
the framing of the project and should be read with this.

---

## 1. Definitions (the paper's eq. 1 and 2)

Per asset, per trading session D, over trades `i` with price `p_i`, volume `q_i`
and aggressor sign `ε_i ∈ {+1,-1}`:

```
V_D = Σ_i q_i                            (daily traded volume)
σ_D = (max_t p_t − min_t p_t) / p_0      (daily volatility)
```

**`σ_D` is the intraday range divided by the first price of the session**, not the
standard deviation of returns. The paper says "which we define for simplicity as".
This matters: a range-based σ is roughly 3-4x a close-to-close std for the same
process, so `Y` is not comparable to a study using a different σ. Any `Y` we
report must state which σ it used.

Metaorder impact:

```
I(Q) = E[ ε · (p_e − p_s) ]
I(Q)/σ_D = Y · (Q/V_D)^(1/2),    Y ∈ [0.5, 1]
```

- `ε`: the sign of the metaorder.
- `p_s`: the start mid price, **just before the execution of the first child order**.
- `p_e`: the end mid price, **just before the execution of the market order
  immediately following the last child order** - whoever's order that is. It is
  *not* the price immediately after the last child.
- The paper writes `I` in price differences in eq. 2 but records "log price at
  metaorder start and end" in Algorithm 1. We use log prices throughout; over a
  metaorder's horizon the two agree to first order.

## 2. Algorithm 1 - generating synthetic metaorders

Per stock, per date:

1. Load and clean trade data (the paper's example: remove the opening and closing
   periods).
2. Compute `V_D` and `σ_D` per eq. 1.
3. Randomly assign trades to traders using the mapping function (§3), **preserving
   the true chronological order of trades**.
4. Sort trades by trader, then timestamp.
5. **A metaorder is a sequence of trades of the same sign from the same trader**
   (and, per the paper's prose definition, within the same trading session).
6. Per metaorder record: log price at start and end, number of child orders,
   volume traded, anything else relevant.
7. Aggregate, and **return only metaorders with more than one child order**.

## 3. Algorithm 2 - the mapping function

Two degrees of freedom only: `N`, the number of traders in a given day, and `F`,
the distribution of their trading frequency.

1. Draw `f_i ~ F` for `i = 1..N`.
2. `p_i = f_i / Σ_j f_j`.
3. Cumulative `c_i = Σ_{j≤i} p_j`, `c_0 = 0`.
4. For each order on the tape, in order: draw `U ~ Uniform(0,1)`, find `i` with
   `c_{i-1} ≤ U < c_i`, assign the order to trader `i`.

That is one iid categorical draw per trade. `F` is either:

- **homogeneous**, `f ≡ f_0`, so `p_i = 1/N` - used for most figures; or
- **power law**, `P(f) ∝ f^(-α)`, with `α = 2` in every figure that uses it. The
  support of `f` is not given (§8 Q1).

The paper motivates the power law by noting that real trader participation is
power-law distributed, a few traders accounting for most orders.

## 4. Parameters actually used, figure by figure

| Fig | Asset | Period | N | F | Extra |
|---|---|---|---|---|---|
| 1 | EuroStoxx future, Eurex only | 2016-09 → 2018-08 | 4 and 40 | homogeneous | ~3M metaorders each |
| 2L | 7 Euronext Paris stocks | 2021 → 2023 | 20 | homogeneous | ~3M per stock |
| 2R | same, robustness | 2021 → 2023 | varied | varied | legend = (stock; dist; N; α) |
| 3 | BNP Paribas | 2020 → 2023 | 20 | homogeneous | duration study, Y = 0.6 |
| 4 | BNP Paribas | 2020 → 2023 | 20 | power law α=2 | **> 5 child orders** |
| 5 | BNP Paribas | 2021 → 2023 | 4 | power law α=2 | **> 5 child orders**, β ≈ 0.2 |
| 6 | BNP Paribas | 2021 → 2023 | 10 | homogeneous | size/length distributions |
| 7 | BNP, sign-shuffle check | 2020 → 2023 | 20 | homogeneous | impact ≈ 0 |
| 8 | synthetic prices | - | 4 | power law α=2 | see §7 |

Notes on the paper's own typos: Fig. 1's caption says "4 trades (resp. 40 trades)"
where it means traders; Fig. 8's caption writes the frequency exponent as `χ=2`
where it means `α=2`.

In Fig. 1 the prefactor is *tuned* through `N`: "by fine-tuning the number of
traders, one may recover the correct prefactor Y ≈ 0.5". So `Y` is not a clean
prediction of the method - `N` is a free knob that moves it. The exponent is the
robust output; the prefactor is not. **This is the single most important caveat
for our project**, because it means agreement on `Y` is weak evidence and only
δ is worth validating.

## 5. Results to compare against

- Clean square root over ~4 decades of `Q/V_D`, noisy for `Q/V_D ≲ 5×10⁻⁶`, which
  "might possibly be considered as linear".
- `Y ≈ 0.5` (Figs 1, 2), `Y = 0.6` (Fig 3). The paper allows `Y ∈ [0.5, 1]` and
  says it has seen stocks slightly outside, "but typically of order one".
- Impact approximately independent of duration `T` for `T ≳ 30 s` (Fig 3). The
  paper's own explanation: σ contributes √T, volume contributes T, so T cancels.
- Synthetic metaorder durations are mostly **2-5 minutes** - shorter than
  proprietary metaorders (CFM executes over a full day) but consistent with the
  TSE average. Duration is tunable via the mapping parameters.
- Concave execution profile, eq. 3: `I(φQ) = √φ · I(Q)`, φ = executed fraction.
- Post-execution decay, eq. 4: `I(Q,z) = I(Q)·(z^(1-β) − (z−1)^(1-β))` with
  `z = t/T ≥ 1` and **t = 0 at the START of the metaorder**. Fitted `β ≈ 0.2`,
  against `β = 0.22` in Bucci et al. and the propagator prediction
  **`β = (1−γ)/2`** where `γ ≈ 0.5` is the decay exponent of the trade-sign
  autocorrelation. (`(1−0.5)/2 = 0.25`. The fitted 0.2 is close but not equal; the
  paper does not comment on the gap.)
- Metaorder sizes centred near `10⁻³ V_D`. Child-order count is power law with
  `1+µ = 4.5`, i.e. `µ = 3.5` - much steeper than the Lillo-Mike-Farmer
  expectation of `1 ≤ µ ≤ 2`. The paper flags this as a known discrepancy.

## 6. The paper's sanity checks (appendix)

1. **Sign shuffle.** Randomly shuffle trade signs, re-run: impact ≈ 0 (Fig 7).
2. **Chronology shuffle.** Randomly modify the chronology "keeping real permanent
   impact for each trade" changes the impact law. No quantitative detail is given.
3. **Synthetic uncorrelated prices.** `r_t = ε_t q^χ`, `χ = 0.5`, `q ~ U(1,100)`,
   iid signs → reconstruction gives **linear** impact, not square root (Fig 8).
4. **Synthetic propagator prices.** Signs with autocorrelation `C(l) = l^(-γ)` and
   kernel `G(l) = l^(-β)`, `β = (1−γ)/2` → reconstruction **still gives linear**
   impact (Fig 8).

## 7. What checks 3 and 4 do and do not say about Simulator A

The earlier draft of this file read check 4 as a direct hit on this study - that
Simulator A is exactly the case where reconstruction is known to fail. **That
reading is wrong, and the distinction is the crux of this project.**

In the paper's check 4 the synthetic tape contains **no metaorders at all**. The
sign autocorrelation is imposed as a statistical property of an iid-ish sign
process; there is no order splitting, no parent order, no ground truth. The
reconstruction is therefore grouping trades that were never related, and gets
linear impact.

Simulator A **plants real metaorders**
with true labels, and its sign autocorrelation is *generated by* that splitting.
That is a different tape. The authors' own follow-up (arXiv:2509.05065, see
[related_work.md](related_work.md)) runs a proxy reconstruction on a simulated
tape that *does* contain planted metaorders and recovers the square root. So the
two results together say:

> Sign autocorrelation alone is not enough. Genuine order-splitting structure is
> the ingredient the reconstruction needs.

That is a useful prior, not a refutation. It also adds a third possible outcome
to the two obvious ones: **reconstruction reads ≈ linear (δ → 1)** when the
underlying splitting structure is weak or mismatched. Fig 8
and Naviglio et al. (2501.17096) both point that way at small sizes, and
2509.05065 reports exactly that - reconstruction turning linear for small
`Q/V_D` - even in the case where it works overall.

### The real risk for Simulator A: is δ_true actually tunable?

The starting assumption was `δ_true = 1 − β`, from

```
I_peak ≈ G0 · Σ_{k=1..n} (l0 + k/φ)^(−β)  ∝  φ^β · n^(1−β)
```

This is the impact of **one metaorder in an otherwise silent market**: it is the
kernel sum and nothing else. In a full tape, a metaorder's measured impact also
contains the contribution of every other metaorder active at the same time, and
those are correlated with it through the shared sign process. The entire argument
of 2509.05065 is that a *superposition of correlated metaorders* in a propagator
framework yields square-root impact. If that mechanism operates in Simulator A,
the oracle exponent on a full tape may sit near 0.5 **regardless of β**, and the
premise "simulate markets with known δ ∈ {0.3, 0.5, 0.7}" quietly fails.

Two ways to keep the study valid, to decide before building the simulator:

- **(i) Measure the oracle, do not assume it.** Treat the oracle-fitted δ as the
  ground truth and plot reconstructed δ against *measured oracle* δ in Fig 1,
  with `1 − β` shown only as a reference. Fig 1 stays meaningful whatever the
  superposition does, because both arms are measured identically on the same
  tape. The closed form above becomes a unit test (one metaorder, silent market),
  not the x-axis. **Recommended.**
- **(ii) Add a direct-impact simulator variant** where each metaorder is given
  impact `∝ Q^δ_true` by construction, as 2509.05065 does with δ = 1/2. This
  buys exact control of δ_true at the cost of being less mechanistic, and makes
  a good control arm against (i).

Doing both is cheap and makes Fig 1 robust to the objection "your x-axis was not
really the truth". This is the main thing the simulator has to settle before the
recovery study means anything.

**RESOLVED - see [findings.md §1-2](findings.md).** The superposition worry did
not materialise: the oracle exponent moves monotonically with beta over better
than a factor of two, so there is a ground truth to recover. But the oracle
exponent is *not* `1 - beta`, for a different and more mundane reason - sign-only
impact measured against a volume ratio, with dispersed volumes, is an
errors-in-variables problem that roughly halves the fitted slope. Option (i),
measuring the oracle rather than assuming it, is now mandatory rather than
merely prudent.

Option (ii) was built in a stronger form than planned. Rather than imposing
`∝ Q^δ_true` by hand, Simulator B is a latent order book, where the square root
comes out of consuming locally linear liquidity and is not a parameter at all.
Its measured oracle exponent, 0.52, agrees with its structural 1/2 - which is
the control arm this section asked for, and also settles the mechanism question
in [findings.md §9](findings.md). A latent book cannot sweep δ, so Simulator A
remains the instrument for the range and Simulator B is a fixed-truth point
test.

## 8. Open questions, and which ones are now closed

**Q1. "Sampling without replacement" - CLOSED.** The paper says the mapping
"corresponds to sampling without replacement. We find this feature essential for
recovering the SQL", which appears to contradict Algorithm 2's iid draws. The
follow-up paper resolves it: it describes the algorithm as "preserving the exact
trade history and sampling **trades** without replacement, two conditions that
turn out to be essential". It is about trades, not traders: **each trade is
consumed by exactly one synthetic trader, so the metaorders partition the tape**,
and the tape is never reordered. Algorithm 2 as printed already satisfies this.
No quota mechanism is needed. `SamplingMode::FixedQuota` stays in the API as a
robustness variant, not as the baseline.

**Q2. Is a "run" consecutive on the tape or within the trader's own stream? -
CLOSED, by consistency.** Algorithm 1 sorts by (trader, timestamp) before
defining the run, which implies the trader's own stream. The arithmetic settles
it: with `N = 20` homogeneous traders, two *tape*-consecutive trades share a
trader with probability 1/20, so tape-consecutive runs would have mean length
≈ 1.05 and almost nothing would survive the "> 1 child order" filter - yet the
paper reports ~3M metaorders with sizes near `10⁻³ V_D`, child counts out to a
power-law tail, and durations of 2-5 minutes. Only the per-trader reading
produces that. Baseline: `RunScope::InTraderStream`.

**Q3. Power-law support for `f`. OPEN (ours to choose).** Only the ratios
`f_i/Σf_j` matter, so the lower cutoff sets the scale and the *upper* cutoff
controls how heterogeneous the traders are. Proposal: `f ~ Pareto(f_min = 1,
α = 2)` truncated at `f_max`, with `f_max ∈ {10, 10², 10³}` as a robustness
sweep. For `α = 2` the mean exists but the variance does not, so `f_max` has
real influence at `N = 20`.

**Q4. Is the mapping redrawn each session? Assumed yes.** The paper describes the
mapping as assigning IDs "to each market order executed on a particular day", and
metaorders live inside one session. `MappingParams::redraw_each_day = true`.

**Q5. "Mid price" on a tape with no quotes. OPEN, and it bites on real data.** The
paper has Euronext/Eurex book data, so `p_s` and `p_e` are true mids. Binance
aggTrades give **trade prices only**. Substituting the last trade price injects a
bid-ask bounce with a *systematic* component: for a buy metaorder the last child
lifts the ask, so `p_e` is an ask-side print, while `p_s` is unconditioned.
That adds roughly `+s/2` to every measured `I`, independent of `Q`.
A constant `c` added to `I(Q)` flattens the log-log slope at small `Q`
(`log(I_true + c) → log c`), so it **biases δ downward in exactly the small-`Q`
region the paper already calls noisy**. Mitigations, in order of preference:
  1. restrict the fit to `Q/V_D` above the contaminated region, and *show* the
     fitted δ as a function of that cutoff;
  2. use a mid proxy - midpoint of the last opposite-sign pair of trades, or
     Binance `bookTicker` data for a sub-period as a cross-check;
  3. estimate `c` as a free additive constant and report δ both ways.
  This is a limitation the write-up must state plainly, not a detail.

**Q6. Units. Resolved by construction.** `x = Q/V_D` is a ratio, so any unit works
as long as `Q` and `V_D` agree. For crypto we use base-asset quantity throughout
(not notional), and say so. `ε` is the metaorder's sign.

**Q7. Child-count cutoff.** Baseline `n ≥ 2` (Algorithm 1 step 7). The paper uses
`n > 5` for the profile and decay figures (Figs 4, 5), so we do the same there,
and treat the cutoff as a robustness parameter.

**Q8. No reference implementation.** The paper publishes no code and no repository
is linked. 2509.05065 says "the proposed study and code can be readily extended",
implying code exists but it is not public. Contacting the authors is optional; with
Q1 and Q2 closed, nothing blocks implementation.

## 9. What the paper does *not* specify, so it is ours to defend

Some choices get attributed to the paper that are not in it:

- **No fitting procedure is given.** No binning scheme, no weighting, no error
  bars anywhere in the paper. The binned log-log WLS, the nonlinear cross-check
  and the day-block bootstrap are entirely our method. Two choices inside that
  are deliberate and worth defending. Bootstrap resampling is over whole
  trading days rather than over individual metaorders, because metaorders
  within a day share one price path and resampling them independently would
  treat correlated observations as independent and understate every interval in
  these notes. And `σ_D` and `V_D` always come from the metaorder's own
  session - never a global average and never a later one - so no number here
  depends on information that was not available when the metaorder ran.
- **No duration filter is stated.** The `30 s` figure is read off Fig. 3's
  plateau, not imposed by the authors.
- **`β ≈ 0.19`** is really `β ≈ 0.2` (the paper's fit), against 0.22
  in Bucci et al. and `(1−γ)/2 = 0.25` from the propagator.
- **`Y ≈ 0.5`** is right for Figs 1-2 but `Y = 0.6` in Fig 3, and `Y` is tuned
  through `N` (§4).

## 10. Mapping onto this repo

| Paper | Code |
|---|---|
| eq. 1, `V_D`, `σ_D` | `impact::day_stats` → `DayStats` |
| eq. 2, `I`, `p_s`, `p_e` | `Metaorder::impact`, `impact::measure` |
| Algorithm 2 | `impact::assign_trader_ids`, `MappingParams{n_traders, freq, alpha}` |
| Algorithm 1 steps 4-7 | `impact::reconstruct`, `RunScope`, `MeasureFilters::min_children` |
| ground truth (ours) | `Trade::true_metaorder`, `impact::oracle_metaorders` |
| eq. 3 profile | `impact::execution_profile`, `apps/run_checks.cpp` |
| eq. 4 decay | `impact::decay_profile`, `apps/run_checks.cpp` |
| sanity checks 1-4 | `impact::shuffle_signs`, `shuffle_chronology`, `random_walk_prices`, `apps/run_checks.cpp` |
| §8 Q1 variant | `SamplingMode::FixedQuota` |
| §8 Q2 variant | `RunScope::OnTape` |
| 2502.16246 §4.2 identity shuffle | `impact::shuffled_true_labels`, `apps/run_checks.cpp` |
| 1412.0141 latent order book | `impact::sim::LatentBookParams`, `apps/run_latent.cpp` |
| "fine-tuning the number of traders" (§4) | `apps/run_identification.cpp` |
| the fitting procedure, which is ours (§9) | `impact::Estimator`, `apps/run_estimators.cpp` |

`impact::reconstruct` takes the tape and trader IDs and must never read
`Trade::true_metaorder`; the type comment says so and the tests enforce it (pass
a tape with the labels scrambled and check the output is unchanged).
