#pragma once

#include <impact/sim/flow.hpp>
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
struct PropagatorParams {
  // --- Kernel ---
  double G0 = 1.0e-4;
  double l0 = 1.0;
  double beta = 0.5;

  /// Volume exponent. 0 is sign-only impact, where a metaorder's price effect
  /// depends on how many child orders it sent and not on how big they were.
  /// That is the cleanest way to read the kernel exponent off the tape, and it
  /// is also the setting under which a volume-based size variable carries
  /// measurement error - so the study is run at psi = 1 as well, and the
  /// difference between the two is itself a result. See notes/findings.md s2a.
  double psi = 0.0;

  /// The kernel is truncated at this many trade lags. Power-law kernels with
  /// beta < 1 have a non-summable tail, so some cutoff is unavoidable; what
  /// makes it harmless is that impact is measured as a DIFFERENCE of log price
  /// over a metaorder's span, and the truncation error varies smoothly in t, so
  /// it largely cancels between the two endpoints. Must comfortably exceed the
  /// longest metaorder span, which is child_max / phi_min trades.
  std::size_t kernel_max_lag = 1u << 21;

  // --- Exogenous noise, so volatility is not purely trade-driven ---
  double sigma_xi = 1.0e-5;  ///< per-trade std of the news term

  // --- Order flow. Mirrors FlowParams; flow() packages it up. ---
  double trade_rate = 1.0;
  double metaorder_rate = 0.1;
  double child_tail_mu = 1.5;
  std::int64_t child_min = 2;
  std::int64_t child_max = 10000;
  double phi_min = 0.01;
  double phi_max = 0.30;
  ChildSchedule child_schedule = ChildSchedule::Poisson;
  double vol_log_mean = 0.0;
  double vol_log_sd = 1.0;

  // --- Sessions ---
  std::int32_t n_days = 50;
  double seconds_per_day = 86400.0;
  double intraday_amplitude = 0.0;  ///< see FlowParams; zero keeps the tape flat

  double initial_price = 100.0;
  std::uint64_t seed = 0;

  /// The flow half of these parameters, for the shared generator. Simulator B
  /// takes the same struct, so one seed produces one order flow and the two
  /// simulators differ only in how it is priced.
  [[nodiscard]] FlowParams flow() const {
    FlowParams f;
    f.trade_rate = trade_rate;
    f.metaorder_rate = metaorder_rate;
    f.child_tail_mu = child_tail_mu;
    f.child_min = child_min;
    f.child_max = child_max;
    f.phi_min = phi_min;
    f.phi_max = phi_max;
    f.child_schedule = child_schedule;
    f.vol_log_mean = vol_log_mean;
    f.vol_log_sd = vol_log_sd;
    f.n_days = n_days;
    f.seconds_per_day = seconds_per_day;
    f.intraday_amplitude = intraday_amplitude;
    f.seed = seed;
    return f;
  }
};

/// Alias kept so callers that only ever wanted the flow diagnostics do not have
/// to care that the generator moved.
using SimSummary = FlowSummary;

/// E[n] of the truncated Pareto child count.
[[nodiscard]] double expected_children(const PropagatorParams& params);

/// trade_rate - metaorder_rate * E[n]; negative is rejected by simulate().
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
