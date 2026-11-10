#pragma once

#include <impact/types.hpp>

#include <cstdint>

namespace impact::sim {

/// Simulator A: a propagator market with ground-truth metaorders.
///
///   log p_t = log p_0 + sum_{s<=t} G(t-s) * eps_s * (v_s/vbar)^psi
///                     + sum_{s<=t} xi_s
///   G(l)    = G0 / (l0 + l)^beta,     0 < beta < 1
///   xi_s    ~ iid N(0, sigma_xi^2)
///
/// Lags are counted in market trades, not clock time. The tape superimposes
/// Poisson noise-trader flow with planted metaorders that carry true labels, so
/// a reconstruction can be scored against the truth.
///
/// IMPORTANT: delta_true = 1 - beta is the closed form for ONE metaorder in an
/// otherwise silent market (see isolated_peak_impact). On a full tape a
/// metaorder's measured impact also picks up the correlated flow of every other
/// metaorder running at the same time, and that superposition may pull the
/// exponent somewhere else entirely. The oracle exponent must therefore be
/// MEASURED on each tape, never assumed from beta. See notes/method.md s7.
/// How a metaorder spreads its child orders over its execution.
enum class ChildSchedule {
  /// Exponential gaps at rate phi * trade_rate. Each child competes with the
  /// rest of the flow as an independent Poisson stream, so the chance the very
  /// next trade on the tape belongs to the same metaorder is phi. This is what
  /// gives the sign series realistic short-lag autocorrelation, and it is the
  /// default.
  Poisson,
  /// Exact gaps of 1/(phi * trade_rate) seconds - a metronome. This is the
  /// idealisation isolated_peak_impact() assumes, so it is useful for
  /// validating the price machinery, but it suppresses lag-1 sign correlation
  /// almost to zero: with deterministic spacing a metaorder practically never
  /// trades twice in a row, because the gap has to contain zero Poisson
  /// arrivals from everybody else.
  Deterministic,
};

struct PropagatorParams {
  // --- Kernel ---
  double G0 = 1.0e-4;
  double l0 = 1.0;
  double beta = 0.5;
  double psi = 0.0;  ///< volume exponent; 0 = sign-only impact

  /// The kernel is truncated at this many trade lags. Power-law kernels with
  /// beta < 1 have a non-summable tail, so some cutoff is unavoidable; what
  /// makes it harmless is that impact is measured as a DIFFERENCE of log price
  /// over a metaorder's span, and the truncation error varies smoothly in t, so
  /// it largely cancels between the two endpoints. Must comfortably exceed the
  /// longest metaorder span, which is child_max / phi_min trades.
  std::size_t kernel_max_lag = 1u << 21;

  // --- Exogenous noise, so volatility is not purely trade-driven ---
  double sigma_xi = 1.0e-5;  ///< per-trade std of the news term

  // --- Order flow ---
  /// Total trade rate on the tape, per second. Noise-trader arrivals are set to
  /// whatever is left after metaorder children, so the realised total rate
  /// matches this in expectation and a metaorder's participation rate means
  /// what it says.
  double trade_rate = 1.0;
  double metaorder_rate = 0.1;  ///< metaorder starts per second (Poisson)
  double child_tail_mu = 1.5;   ///< P(N > n) ~ n^-mu, truncated Pareto
  std::int64_t child_min = 2;
  std::int64_t child_max = 10000;
  double phi_min = 0.01;  ///< participation rate drawn U(phi_min, phi_max)
  double phi_max = 0.30;
  ChildSchedule child_schedule = ChildSchedule::Poisson;
  double vol_log_mean = 0.0;  ///< lognormal volumes, for children and noise alike
  double vol_log_sd = 1.0;

  // --- Sessions ---
  std::int32_t n_days = 50;
  double seconds_per_day = 86400.0;  ///< crypto trades 24/7; UTC days

  double initial_price = 100.0;
  std::uint64_t seed = 0;
};

/// Diagnostics from a run. Worth recording next to any fit: the realised
/// metaorder share of flow is the quantity that decides whether the
/// superposition problem above actually bites.
struct SimSummary {
  std::int64_t n_trades = 0;
  std::int64_t n_metaorders = 0;      ///< planted, including any truncated at the horizon
  std::int64_t n_child_trades = 0;
  double child_fraction = 0.0;        ///< child trades / all trades
  double noise_rate = 0.0;            ///< derived noise-trader arrival rate
  double expected_children = 0.0;     ///< E[n] of the truncated Pareto
};

/// Mean number of child orders per metaorder, E[n], for the truncated Pareto
/// implied by `child_tail_mu`, `child_min` and `child_max`.
[[nodiscard]] double expected_children(const PropagatorParams& params);

/// Noise-trader arrival rate implied by the parameters:
/// trade_rate - metaorder_rate * E[n]. Negative means the metaorders alone
/// would exceed the requested total trade rate, which simulate() rejects.
[[nodiscard]] double implied_noise_rate(const PropagatorParams& params);

/// Fill `tape[i].price` with the propagator price path implied by `params`,
/// using the signs, volumes and ORDER of the trades already in `tape`. Kernel
/// lags are trade counts, so what sits between two trades matters.
///
/// Exposed so the price machinery can be checked against isolated_peak_impact()
/// on a hand-built tape. A trade with sign 0 contributes nothing to the flow,
/// which is how a "silent" filler trade is expressed - that is what lets a
/// single metaorder be placed at a chosen participation rate with nothing else
/// moving the price.
void apply_price_path(const PropagatorParams& params, Tape& tape, std::uint64_t news_seed);

/// Generate a tape with true metaorder labels, chronologically ordered.
/// Throws std::invalid_argument on an inconsistent parameter set.
[[nodiscard]] Tape simulate(const PropagatorParams& params, SimSummary* summary = nullptr);

/// Peak impact of a single metaorder of `n` children executed at participation
/// rate `phi` into an otherwise silent market, in log price:
///
///   I_peak = G0 * sum_{m=0}^{n-1} (l0 + m/phi)^-beta   ~   phi^beta * n^(1-beta)
///
/// The m = 0 term is the last child's own instantaneous impact; the others are
/// the decayed impact of the children before it. Assumes psi = 0.
[[nodiscard]] double isolated_peak_impact(const PropagatorParams& params, std::int64_t n,
                                          double phi);

}  // namespace impact::sim
