#pragma once

#include <impact/types.hpp>

#include <cstdint>
#include <vector>

namespace impact {

/// The stylized facts a reconstruction is judged against, other than the
/// impact law itself.
///
/// These exist because of what Goliath & Gebbie (2602.19590) report: on
/// Johannesburg data, the reconstruction settings that reproduce metaorder
/// impact conflict with the settings that reproduce order splitting, and they
/// cannot say which answer is wrong because real data has no labels. Measuring
/// both here, against a tape whose truth is known, is what turns that tension
/// into a statement about which criterion misleads.

/// Exponent of the trade-sign autocorrelation, C(l) ~ l^-gamma, from a
/// log-log fit over [lag_min, lag_max].
///
/// Lillo, Mike & Farmer predict gamma = mu - 1 where mu is the tail exponent of
/// the metaorder size distribution. On a tape built by splitting Pareto-sized
/// parent orders that relation holds by construction, which makes it a usable
/// target for a parameter search and a usable check on one.
[[nodiscard]] double sign_autocorrelation_exponent(const Tape& tape, int lag_min, int lag_max);

/// Hill estimator for the tail exponent mu of the child-count distribution,
/// P(N > n) ~ n^-mu, computed on the largest `tail_fraction` of the sample.
///
/// Hill is the maximum-likelihood estimator for the tail index of a Pareto
/// sample, which is the right tool here - unlike the impact law, this really is
/// a power-law *distribution*. Child counts are integers, so the estimate is
/// biased low for samples dominated by the smallest counts; `n_min` drops those.
[[nodiscard]] double size_tail_exponent(const std::vector<Metaorder>& metaorders,
                                        double tail_fraction, std::int64_t n_min);

/// The Lillo-Mike-Farmer relation, measured on both sides.
struct LmfCheck {
  double gamma = 0.0;            ///< from the tape's sign series
  double mu = 0.0;               ///< from the metaorders handed in
  double predicted_gamma = 0.0;  ///< mu - 1
  double residual = 0.0;         ///< gamma - (mu - 1); zero is consistency
  std::int64_t n_metaorders = 0;
};

[[nodiscard]] LmfCheck lmf_check(const Tape& tape, const std::vector<Metaorder>& metaorders,
                                 int lag_min = 4, int lag_max = 256,
                                 double tail_fraction = 0.1, std::int64_t n_min = 2);

}  // namespace impact
