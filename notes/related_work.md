# Novelty check

Run 2026-11-05. Searched for work citing arXiv:2503.18199 and for prior
simulated-ground-truth validations of metaorder reconstruction.

**Headline: the specific gap is still open, but the easy framing of it is out of
date and overstates the novelty.** It is not true that "nobody has tested whether
the method recovers the right exponent". Two papers have moved into this space -
one by the original authors - and a third is a direct competitor on the empirical
side. The gap that survives is narrower and needs stating precisely.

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

**Two things make this not the study we are planning:**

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

## 2. arXiv:2602.19590 - the closest competitor

Goliath & Gebbie, *Metaorder modelling and identification from public data*,
23 Feb 2026, revised 3 Sep 2026.

- Tests whether **Lillo-Mike-Farmer order-splitting theory** can be recovered
  from anonymous public data, on transaction and quote data for 239 large JSE
  stocks, 2023-2025.
- **Grid-searches the reconstruction parameters**, which is the same robustness
  axis as our planned Fig. 3.
- Finds a tension: parameter settings tuned to reproduce metaorder impact
  stylized facts give a poor LMF relation, and settings tuned to the LMF
  relation reproduce it only by construction. Concludes the results are
  consistent with LMF theory but do not directly validate it.

This is a real critique of reconstruction robustness, published before us, and it
must be cited and engaged with rather than discovered by a referee. But it is an
**empirical** study on real data with no ground truth: it cannot say whether a
recovered exponent is right, only that different knobs give different answers.
Our simulated-truth angle is complementary to it, and its findings predict that
our Fig. 3 sensitivity panel will not be flat.

## 3. arXiv:2501.17096 - why public-data estimation is hard

Naviglio, Bormetti, Campigli, Rodikov & Lillo, *Why is the estimation of metaorder
impact with public market data so challenging?*, 28 Jan 2025, revised 3 Dec 2025.

Argues that price-and-trade models built on public data give average price paths
that are qualitatively wrong: **"the price increases linearly, rather than in a
concave way, during the execution"**, with very little post-execution reversion.
Attributes this to models failing to capture the origin of order-flow
autocorrelation, and proposes a modified Transient Impact Model in which only a
fraction of metaorder trading triggers market order flow.

Same direction of failure as 2503.18199's own Fig. 8 and as 2509.05065's
small-`Q` drift: **linear, not concave**. Three independent routes now point at
the same bias. That is the prior going into the recovery study, and it is a
prediction we can test rather than a result we have to hope for.

## 4. Context papers worth having read

- **arXiv:2411.13965** Sato & Kanazawa - complete TSE survey with real trader
  IDs. The ground-truth benchmark the whole literature leans on.
- **arXiv:2502.16246** Maitrier, Loeper, Kanazawa & Bouchaud, "The double
  square-root law". Reference [14] of our paper, and the origin of the
  reconstruction idea: shuffling *real* TSE trader IDs preserves the SQL. Worth
  reading, because it is the strongest existing evidence that the exact mapping
  does not matter, and therefore the strongest argument against our hypothesis.

## 5. What is left that is genuinely ours

Stated tightly, so it survives contact with a referee:

1. **The published mapping function has never been run against a known ground
   truth.** 2509.05065 validates a *different*, parameter-informed proxy. The
   `(N, F)` synthetic-trader-ID algorithm of 2503.18199 - the one anyone
   reproducing the paper would use - has only ever been run on real data where
   the answer is unknown.
2. **δ_true has never been varied.** Every simulated check to date imposes or
   assumes δ = 1/2. Whether the estimator tracks the truth or pulls toward 1/2
   is untested, and it is the question that decides whether the method can be
   used to *measure* an exponent rather than to *confirm* one.
3. **Crypto.** Donier & Bonart (2015) established δ ≈ 0.5 on Mt.Gox with real
   IDs, so the result is not new; running the validated-or-not estimator on
   Binance is an application, not a finding. Treat it as such.

Honest framing for the write-up: not "nobody has validated this", but "the one
simulated validation uses a different and parameter-informed proxy at a single
known exponent; we test the published estimator across a range of exponents".

## 6. Consequences for how we build it

- **Implement the paper's mapping function, not a convenient variant.** That is
  the whole point of difference from 2509.05065.
- **Add a replication arm.** Implementing 2509.05065's Algorithm 2 proxy
  (size-informed grouping with an inter-time threshold) alongside the
  trader-ID mapping costs little and lets us say which of the two is
  responsible for any bias. Strongly worth it.
- **Pull Simulator B forward if Simulator A shows the superposition problem** of
  [method.md §7](method.md). If oracle δ in Simulator A sits near 0.5 whatever β
  is, a mechanism where the exponent is genuinely tunable becomes the critical
  path rather than a robustness extra.
- **Small `Q/V_D` is where the action is.** All three papers point at a drift to
  linear there. Our fit must report δ as a function of the lower cutoff on
  `Q/V_D` rather than picking one range, and the mid-price substitution issue
  ([method.md §8 Q5](method.md)) contaminates the same region on Binance data -
  these two effects have to be disentangled before any claim about small sizes.
- **Cite and engage 2602.19590 explicitly.** Its grid-search critique and our
  ground-truth study answer different halves of the same question.
