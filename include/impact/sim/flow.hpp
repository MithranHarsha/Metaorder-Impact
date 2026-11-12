#pragma once

#include <impact/types.hpp>

#include <cstdint>

namespace impact::sim {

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

/// Everything about the order flow and nothing about the price.
///
/// Both simulators draw their flow from here, so the only difference between
/// them is how a trade moves the price. That matters: a bias that shows up
/// under a decay kernel and again under a latent order book, on flow drawn
/// from the same generator with the same seed, cannot be an artefact of the
/// order flow.
struct FlowParams {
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

  std::int32_t n_days = 50;
  double seconds_per_day = 86400.0;  ///< crypto trades 24/7; UTC days

  /// Depth of the intraday activity profile, as a fraction of the mean rate.
  ///
  /// Real volume is several times higher near the open and close than in the
  /// middle of a session, which is why 2502.16246 and 2606.24019 normalise on
  /// fifteen-minute bins rather than on whole sessions. With this at zero the
  /// tape is flat and that choice has nothing to bite on, so a de-seasonalising
  /// arm measured on it would be vacuous.
  ///
  /// The rate is modulated as 1 + amplitude * cos(2 pi u) over the fraction u
  /// through a session, so it peaks at both ends and the mean rate is exactly
  /// unchanged - which keeps every other parameter meaning what it says.
  /// Amplitude must stay below 1. Noise arrivals and metaorder starts are
  /// modulated; child spacing within a metaorder is not, so the participation
  /// rate of a metaorder still means what it says over its own span.
  ///
  /// Zero by default, so every result taken before this existed reproduces.
  double intraday_amplitude = 0.0;

  std::uint64_t seed = 0;
};

/// Diagnostics from a flow draw. Worth recording next to any fit: the realised
/// metaorder share of flow is the quantity that decides whether metaorders
/// superpose strongly enough to move the measured exponent on their own.
struct FlowSummary {
  std::int64_t n_trades = 0;
  std::int64_t n_metaorders = 0;      ///< planted, including any truncated at the horizon
  std::int64_t n_child_trades = 0;
  double child_fraction = 0.0;        ///< child trades / all trades
  double noise_rate = 0.0;            ///< derived noise-trader arrival rate
  double expected_children = 0.0;     ///< E[n] of the truncated Pareto
  std::uint64_t price_seed = 0;       ///< the RNG draw a price engine should continue from
};

/// Mean number of child orders per metaorder, E[n], for the truncated Pareto
/// implied by `child_tail_mu`, `child_min` and `child_max`.
[[nodiscard]] double expected_children(const FlowParams& params);

/// Noise-trader arrival rate implied by the parameters:
/// trade_rate - metaorder_rate * E[n]. Negative means the metaorders alone
/// would exceed the requested total trade rate, which generate_flow() rejects.
[[nodiscard]] double implied_noise_rate(const FlowParams& params);

/// Times, signs, sizes, sessions and true labels - everything except prices,
/// which `Trade::price` leaves at zero for a price engine to fill in.
/// Chronologically ordered. Throws std::invalid_argument on an inconsistent
/// parameter set.
[[nodiscard]] Tape generate_flow(const FlowParams& params, FlowSummary* summary = nullptr);

}  // namespace impact::sim
