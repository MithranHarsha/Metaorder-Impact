#pragma once

#include <impact/measure.hpp>

#include <cstdint>
#include <vector>

namespace impact {

struct Bin {
  double x_mean = 0.0;     ///< mean Q/V_D in the bin
  double y_mean = 0.0;     ///< mean I/sigma_D in the bin
  std::int64_t count = 0;
};

/// Result of fitting I/sigma = Y * (Q/V)^delta.
struct Fit {
  double delta = 0.0;
  double Y = 0.0;
  double delta_lo = 0.0;   ///< 2.5th percentile, day-block bootstrap
  double delta_hi = 0.0;   ///< 97.5th percentile
  double Y_lo = 0.0;
  double Y_hi = 0.0;
  std::int64_t n_obs = 0;
  std::int64_t n_days = 0;
  std::int32_t n_boot = 0;
};

struct FitConfig {
  int n_bins = 20;                 ///< logarithmic bins in Q/V_D
  double x_min = 0.0;              ///< 0 = use the data range; paper's clean region starts ~5e-6
  double x_max = 0.0;
  std::int32_t n_boot = 500;
  std::uint64_t seed = 0;
};

/// Logarithmically bin x = Q/V_D and average y = I/sigma_D within each bin.
[[nodiscard]] std::vector<Bin> bin_logspace(const std::vector<Observation>& obs,
                                            const FitConfig& cfg);

/// Weighted least squares of log(y_mean) on log(x_mean), weights = bin count.
[[nodiscard]] Fit fit_loglog(const std::vector<Bin>& bins);

/// Direct nonlinear fit of y = Y x^delta on the bin means, as a cross-check.
[[nodiscard]] Fit fit_nonlinear(const std::vector<Bin>& bins);

/// Day-block bootstrap: resample whole sessions with replacement, refit each
/// time, report 2.5/97.5 percentiles. Resampling individual metaorders would
/// understate the CI because metaorders within a day are correlated.
[[nodiscard]] Fit bootstrap_by_day(const std::vector<Observation>& obs, const FitConfig& cfg);

/// Two-variable extension I/sigma = Y x^delta phi^gamma, to report the role of
/// the participation rate explicitly rather than folding it into Y.
struct FitPhi {
  double delta = 0.0;
  double gamma = 0.0;
  double Y = 0.0;
};

[[nodiscard]] FitPhi fit_with_phi(const std::vector<Observation>& obs, const FitConfig& cfg);

}  // namespace impact
