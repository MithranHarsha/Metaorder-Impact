# Novelty check

First run 2026-11-05, revised 2026-11-11 after a second search and after the
simulator produced results that change what is worth claiming.

**Headline: the gap is real but narrower than the obvious framing of it, and the
most important competing claim is one the original authors have already made on
real data - by eye, without a fitted exponent.** It is not true that nobody has
tested whether anonymous reconstruction recovers the right exponent. What is
true is that nobody has tested it against a known answer.

---

## 1. arXiv:2509.05065 - the authors' own simulated validation

Maitrier, Loeper & Bouchaud, *The Subtle Interplay between Square-root Impact,
Order Imbalance & Volatility II: An Artificial Market Generator*, 5 Sep 2025.
This is reference [35] "in preparation" from 2503.18199.

What it does, from §5 "The puzzling effectiveness of proxy metaorders":

- Builds a **generalized propagator model** simulator with planted metaorders
  carrying true labels - the same shape as our Simulator A.
- Metaorder sizes `Ψ(s) ~ s^(−1−µ)`, common execution rate `φ`, child volumes
  lognormal, and the volume-dependence switched off (`λ = λ' = 0`) for the test.
- Pretends not to know the true mapping, builds a proxy, and compares the
  impact law from the exact matching against the proxy's (their Fig. 9).
- Result: "almost perfect" agreement when `Q/V_D` is not too small, and
  **"the effective behaviour of the reconstructed impact becomes more linear"**
  at small `Q/V_D`. Their explanation: short proxy metaorders often miss the
  start of a real metaorder, which is where impact is most concave.
- They also confirm the theoretical prefactor `Y`.

**Two things make this not the study we are doing:**

1. **It does not use the 2503.18199 mapping function.** Their proxy is a
   different algorithm: split by side, then draw a size `s ~ ψ(s)` and group the
   next `s` same-side orders, subject to an inter-trade time threshold
   `C = 4φ`. That proxy is **handed the simulator's own size distribution and
   execution rate** - it uses the generating parameters. The synthetic-trader-ID
   mapping (`N` traders, frequency law `F`) is never run on simulated data
   anywhere in either paper.
2. **The true exponent is 0.5 throughout.** The square root is an *input* to
   their generator - their own caption calls it "the expected SQL, which is an
   input of our simulation". δ_true is never varied.

So the authors have shown: *a parameter-informed proxy recovers δ = 0.5 when the
truth is 0.5, with a known drift toward linear at small sizes.*

**Checked against their §5 and its Algorithm 2.** Two things this note
previously flagged as open are now settled, and not the way it guessed.

- An early-closed proxy **is kept** at the size it reached. When the gap breaks
  the threshold the loop stops, the trades already assigned keep their proxy ID,
  and the next unassigned trade starts a new one. Our implementation already did
  this, so that was never a judgement call on our side.
- The threshold is **ambiguous in their paper**, not in our reading of it. They
  set `C = 4φ` and then compare the observed gap against `C/φ`, which is 4 and
  carries no time unit; the two are never reconciled. `s_max` for the size draw
  is not stated either.

So the row to quote against them is the literal `C/φ = 4`, returning 0.62 and
1.68 - wrong in both directions by a factor of three between mechanisms, with no
sign change. The negative exponent belongs to the variant with the threshold
disabled, which is not their specification. See
[findings.md §17](findings.md).

## 2. arXiv:2502.16246 §4.2 - the strongest competing claim

Maitrier, Loeper, Kanazawa & Bouchaud, *The double square-root law*. Tokyo
Stock Exchange 2012-2018, with **real account-level trader IDs**.

This is the one to take seriously, and the first version of these notes
undersold it. §4.2 runs the experiment this project runs, on real data:

- Every trade's real trader ID is **permuted within a session** (Fisher-Yates,
  which preserves the empirical distribution of trades per trader exactly).
- Metaorders are rebuilt from the shuffled IDs as runs of same-signed trades.
- Their conclusion: "we recover **exactly the same** square-root impact function
  as for the original metaorders!"

If that holds, identity does not matter, and the premise of this project is
weak. Three things keep it from settling the question:

1. **No fitted exponent is reported for either panel.** The comparison is made
   by overlaying the same square-root guide on both plots in their Fig. 6. There
   is no δ, no confidence interval, and no test.
2. **The two panels do not cover the same sizes.** They note in passing that
   "synthetic metaorders are generally smaller in size compared to real ones" -
   which is the same support mismatch this project controls for by fitting both
   arms over a matched window. A ratio of 1.75 is easy to miss on a log-log plot
   over different ranges with a guide line drawn through it.
3. **The shuffle is not the published algorithm.** It has no free `N`: the
   number of owners and their trade counts come from the truth. Algorithm 2
   invents both. Our §13 result is that this distinction is the whole story.

Their §3 also supports our small-`n` curvature finding independently: they fit
`(i+i₀)^(1−β) − i₀^(1−β)` and get **β = 0.48**, while forcing `i₀ = 0` gives
`1−β = 0.7` with a worse fit. That is the same `l₀`-offset curvature as
[findings.md §2b](findings.md), visible in their data.

Reference [41] is an "in preparation" longer version covering Paris and London.
No 2026 version has appeared; it is a race risk.

## 3. arXiv:2602.19590 - the closest competitor

Goliath & Gebbie, *Metaorder modelling and identification from public data*,
23 Feb 2026, revised 3 Sep 2026.

- Tests whether **Lillo-Mike-Farmer order-splitting theory** can be recovered
  from anonymous public data, on transaction and quote data for 239 large JSE
  stocks, 2023-2025.
- **Grid-searches the reconstruction parameters**, which is the same robustness
  axis as our Fig. 3.
- Finds a tension: parameter settings tuned to reproduce metaorder impact
  stylized facts give a poor LMF relation, and settings tuned to the LMF
  relation reproduce it only by construction. Concludes the results are
  consistent with LMF theory but do not directly validate it.

Its first version fixed **N = 50 or N = 150**. Our [findings.md §6](findings.md)
measures the reconstructed exponent moving from 0.58 at N = 4 to 0.82 at N = 100
against a truth of 0.42, so that choice is not innocent - it is close to a choice
of answer. This is a concrete, ground-truthed critique of a published study and
belongs in the write-up.

**arXiv:2608.30999** (Goliath & Gebbie, 31 Aug 2026) is a separate entry
"intended as a replacement of" 2602.19590 and has since been **withdrawn**. Do
not cite that identifier; updates continue under 2602.19590.

## 4. arXiv:2606.24019 - a 2026 paper doing the thing we argue against

Vasaikar, June 2026. AAPL on Nasdaq TotalView-ITCH, 178 days, about half a
billion events.

- Reconstructs metaorders from anonymous flow as **dominant-side runs in 30 s
  bins** - a fourth distinct reconstruction method.
- **Fixes δ = 1/2 rather than estimating it**: "with the exponent fixed at the
  universal value 1/2". The exponent is never a free parameter.
- Names our mechanism explicitly, calling it *anonymous-reconstruction bias*: a
  dominant-side run absorbs same-signed child flow from other participants and
  over-counts the metaorder's size. It then corrects the **prefactor** for this
  (c_raw 0.69 → c_eff 0.34) while leaving δ fixed.
- Reports the sanity checks we now run: sign shuffle (86% → 51%) and chronology
  shuffle (0 of 80 survive). De-seasonalises on 26 fifteen-minute bins.

This is the cleanest statement of why the work matters: a current paper
identifies the same size-inflation mechanism, corrects the prefactor for it, and
assumes the exponent is immune. Our results say the exponent is not immune. The
two are complementary rather than in conflict.

## 5. arXiv:2501.17096 - why public-data estimation is hard

Naviglio, Bormetti, Campigli, Rodikov & Lillo, *Why is the estimation of metaorder
impact with public market data so challenging?*, 28 Jan 2025, revised 3 Dec 2025.

Argues that price-and-trade models built on public data give average price paths
that are qualitatively wrong: **"the price increases linearly, rather than in a
concave way, during the execution"**, with very little post-execution reversion.
Attributes this to models failing to capture the origin of order-flow
autocorrelation, and proposes a modified Transient Impact Model in which only a
fraction of metaorder trading triggers market order flow.

Same direction of failure as 2503.18199's own Fig. 8 and as 2509.05065's
small-`Q` drift: **linear, not concave**. Three independent routes point the same
way, and our [findings.md §6](findings.md) now measures it against a truth.

## 6. The latent order book, which Simulator B is built from

- **arXiv:1412.0141** Donier, Bonart, Mastromatteo & Bouchaud, *A fully
  consistent, minimal model for non-linear market impact*. The specification
  Simulator B implements: `∂_t φ = D ∂_yy φ + m_t δ(y − y_t)`, far-field slope
  `−L`, price at the sign change of `φ`. For a constant execution rate the
  price path reduces to `y_s = A√(Ds)`, giving `I(Q) ≈ √(2Q/L)` when `m₀ ≫ J`
  and `≈ √(m₀/(Jπ))·√(Q/L)` when `m₀ ≪ J`, with `J = DL`. **Both limits give
  exactly 1/2**, which is why Simulator B is a fixed-truth point test and not a
  sweep. Post-execution decay `I(Q,t>T)/I(Q) = (√t − √(t−T))/√T`.
- **arXiv:1704.02638** the fractional, sub-diffusive extension. This is the
  route to a latent book with a *tunable* exponent in [0, 1/2], if one is ever
  wanted. Not needed for the point test.

Two practical notes from building it, both recorded in
`include/impact/sim/latent_book.hpp`: a single book shared by two-sided flow
does not work at any parameters, and the choice of which price a trade prints at
changes the fitted exponent from 0.50 to 0.23 on a market whose exponent is 1/2
by construction.

## 7. Estimator bias

**arXiv:1208.3524** Virkar & Clauset, on binned power-law fitting: least squares
on log bin means is significantly biased and maximum likelihood is far better.

**This does not transfer directly**, and saying it does would be wrong. That
literature is about fitting a power-law *distribution*, where the MLE reduces to
Hill's estimator. Here the power law is the conditional mean of a regression,
which is a different problem with a different likelihood. The part that does
transfer is the instruction to stop binning before fitting - so the study fits
the same observations four ways and reports the spread
([findings.md §16](findings.md)).

## 8. Context papers worth having read

- **arXiv:2411.13965** Sato & Kanazawa, Phys. Rev. Lett. 135, 257401 (2025) -
  complete TSE survey with real account-level IDs; δ = 1/2 at both the stock and
  the individual-trader level. The ground-truth benchmark the literature leans
  on.
- **arXiv:2308.01112** Sato & Kanazawa - about nine years of TSE, clustering
  accounts statistically into order-splitting and random traders.

## 9. What is left that is genuinely ours

Stated tightly, so it survives contact with a referee. Revised after the
results, and two of the three original claims needed weakening.

1. **The published mapping function has never been run against a known ground
   truth.** Still true. 2509.05065 validates a *different*, parameter-informed
   proxy; 2502.16246 §4.2 permutes real identities, which is the same grouping
   with `N` taken from the truth rather than invented. The `(N, F)`
   synthetic-trader-ID algorithm of 2503.18199 - the one anyone reproducing the
   paper would use - has only ever been run on real data where the answer is
   unknown.
2. **δ_true has never been varied.** Still true, and it is the claim that
   carries the most weight. Every simulated check to date imposes or assumes
   δ = 1/2. Whether the estimator tracks the truth or pulls toward 1/2 is what
   decides whether the method can *measure* an exponent or only *confirm* one.
   We find it tracks the truth and multiplies it.
3. **Two mechanisms, not one.** The bias is measured both where the exponent is
   imposed through a kernel and where it emerges from liquidity, on the same
   order flow. That is new, and it is what stops the finding from being a
   property of one simulator.
4. **Quantified, not asserted.** 2502.16246 §4.2 says the shuffle changes
   nothing; we can say by how much, with an interval, over a matched window, and
   separate the effect of inventing identities from the effect of grouping.

**What we must not claim.** The bias is not universal. With impact scaling with
trade size and sizes dispersed, the reconstruction is nearly unbiased
([findings.md §10](findings.md)). And the exponent is weakly identified rather
than unidentifiable: two markets whose reported exponents agree to within one
error bar can differ in truth by 1.20, not by an arbitrary factor
([findings.md §15](findings.md)). Both belong in the abstract, not in a
limitations paragraph at the end.

## 10. Consequences for how it is built

- **Implement the paper's mapping function, not a convenient variant.** That is
  the whole point of difference from 2509.05065. Done.
- **Carry the identity shuffle as its own arm.** Done, and it turned out to be
  the most informative single control in the study: it is Algorithm 2 with `N`
  set by the truth, and at matched `N` the two agree
  ([findings.md §13](findings.md)).
- **Small `Q/V_D` is where the action is.** All of 2503.18199 Fig. 8,
  2509.05065 and Naviglio et al. point at a drift to linear there, and our §2
  artefact bends the opposite way in the same region. Report δ against the lower
  cutoff rather than picking one range.
- **All five methods, scored against one truth.** Done, and it produced the
  most useful result in the project: 2606.24019's dominant-side runs over short
  clock bins recover the true exponent to within 5-19% on both mechanisms,
  while the synthetic-trader-ID mapping this study set out to examine is 12-85%
  high, its identity-shuffle variant 9-97% high, and 2509.05065's size-informed
  proxy returns anything between −0.08 and
  2.06 times the truth depending on the market - that last one being the method
  whose spec is a paragraph of prose, so its instability is the robust part and
  its two values are not. See [findings.md §17](findings.md).
- **Goliath & Gebbie's tension, resolved.** Both of their criteria are
  label-free, so both can be applied against a known answer. The
  order-splitting criterion is the one that misleads: on both mechanisms it
  selects the worst of the five methods. The impact criterion is better and
  still unreliable. [findings.md §18](findings.md).
- **De-seasonalising on fifteen-minute bins.** Done, and it needed the flow
  generator to grow an intraday activity profile first - on a flat tape the arm
  would have been vacuous, and reporting a null from it would have been
  misleading. It cuts the bias by 11% and does nothing on the flat control, so
  the normalisation window is worth getting right and is not an explanation.
  [findings.md §19](findings.md).
- **Real data.** Eleven sessions of BTCUSDT from the public archives, all five
  methods, no labels and therefore no truth - which is the point of including
  it. At the published settings the published method returns 0.488.
  [findings.md §20](findings.md).
- **Still to do.** More than one asset and more than a fortnight on the real
  side; an activity profile taken from data rather than
  from a cosine; and the fractional latent book of 1704.02638 if a second
  mechanism with a *tunable* exponent is ever wanted.
