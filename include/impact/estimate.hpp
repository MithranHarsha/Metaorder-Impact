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

/// Which estimator turns observations into (delta, Y).
///
/// The published recipe is BinnedLogLog: average y within logarithmic bins of
/// x, then regress the logs of the bin means. Binning first throws information
/// away and is known to bias power-law exponents, so the same tape is also fitted
/// without binning. The comparison is the point: BinnedLogLog against
/// UnbinnedLogLog is the same loss on the same data with the binning removed,
/// so any difference between them belongs to the binning and not to the method
/// under test.
///
/// The bias literature on power laws (Virkar & Clauset, 1208.3524) is about
/// fitting a power-law *distribution*, where the maximum-likelihood estimator
/// reduces to Hill's. That is not this problem - here the power law is the
/// conditional mean of a regression - so the transferable part is only the
/// instruction to stop binning, not the estimator itself.
enum class Estimator {
  BinnedLogLog,    ///< weighted least squares on log bin means. The published recipe.
  BinnedNls,       ///< nonlinear least squares on the bin means, no log transform
  UnbinnedLogLog,  ///< least squares of log y on log x over observations with y > 0
  UnbinnedNls,     ///< nonlinear least squares on raw observations; point estimate only
};

struct FitConfig {
  int n_bins = 20;                 ///< logarithmic bins in Q/V_D
  double x_min = 0.0;              ///< 0 = use the data range; paper's clean region starts ~5e-6
  double x_max = 0.0;
  std::int32_t n_boot = 500;
  std::uint64_t seed = 0;
  Estimator estimator = Estimator::BinnedLogLog;
};

/// Logarithmically bin x = Q/V_D and average y = I/sigma_D within each bin.
[[nodiscard]] std::vector<Bin> bin_logspace(const std::vector<Observation>& obs,
                                            const FitConfig& cfg);

/// Weighted least squares of log(y_mean) on log(x_mean), weights = bin count.
[[nodiscard]] Fit fit_loglog(const std::vector<Bin>& bins);

/// Direct nonlinear fit of y = Y x^delta on the bin means, as a cross-check.
[[nodiscard]] Fit fit_nonlinear(const std::vector<Bin>& bins);

/// Least squares of log y on log x over individual observations with y > 0, with
/// no binning at all.
[[nodiscard]] Fit fit_unbinned_loglog(const std::vector<Observation>& obs, const FitConfig& cfg);

/// Nonlinear least squares of y = Y x^delta on individual observations, which
/// keeps the ones with a negative measured impact that the log fits discard.
/// Point estimate only: the residual sum of squares depends on delta through
/// pow(x, delta), so unlike the other three this one has no per-session
/// sufficient statistics to bootstrap cheaply, and `n_boot` is ignored.
[[nodiscard]] Fit fit_unbinned_nls(const std::vector<Observation>& obs, const FitConfig& cfg);

/// Day-block bootstrap: resample whole sessions with replacement, refit each
/// time, report 2.5/97.5 percentiles. Resampling individual metaorders would
/// understate the CI because metaorders within a day are correlated. Honours
/// FitConfig::estimator.
[[nodiscard]] Fit bootstrap_by_day(const std::vector<Observation>& obs, const FitConfig& cfg);

/// Attenuation correction for a size variable that is a noisy proxy.
///
/// With sign-only impact a metaorder's price effect is set by how many child
/// orders it sent, but the square-root law is written against Q/V_D, a volume
/// ratio. Lognormal child sizes therefore scatter a metaorder along the x axis
/// without moving its impact, and a regression slope on a mismeasured regressor
/// is attenuated toward zero by the reliability ratio.
///
/// The measurement error here is known rather than assumed. For n children of
/// lognormal size with log standard deviation s, Q has relative variance
/// (exp(s^2) - 1)/n, so the variance of log Q around log(n E[v]) is that same
/// quantity to leading order, and
///
///   tau^2 = mean over the fitted sample of (exp(s^2) - 1) / n_children.
///
/// This is the one place in the literature where such a correction can be
/// checked rather than argued, because a simulator sets s and knows the truth.
///
/// `delta_raw` must be a slope fitted over the WHOLE range of Q/V_D, and the
/// variances are taken over the whole sample for the same reason. Restricting
/// to a narrow fit window truncates the spread of the true size while leaving
/// the measurement error untouched, so inside a window the error variance can
/// exceed the observed variance and the reliability ratio comes out negative -
/// which is what happens here on the matched window, and is reported rather
/// than patched over.
///
/// Further caveats worth repeating wherever the number is quoted: the
/// correction is the classical one, while the error here is heteroskedastic
/// (its variance falls with n), so this is a leading-order correction; it
/// applies to an unbinned log-log slope, since binning on a noisy x has its own
/// separate effect; and the per-session term from V_D carries variance of order
/// (exp(s^2) - 1)/trades_D, negligible at realistic session sizes and left
/// out.
struct EivCorrection {
  double tau2 = 0.0;             ///< measurement-error variance in log x
  double var_log_x = 0.0;        ///< total variance of observed log x
  double reliability = 1.0;      ///< lambda = (var_log_x - tau2) / var_log_x
  double delta_raw = 0.0;
  double delta_corrected = 0.0;  ///< delta_raw / lambda
  std::int64_t n_obs = 0;
  /// False when the reliability drops below 0.2, where dividing by it
  /// amplifies noise faster than it removes attenuation, and false when tau2
  /// swallows the whole spread of log x.
  bool usable = false;
};

[[nodiscard]] EivCorrection correct_attenuation(const std::vector<Observation>& obs,
                                                double delta_raw, double vol_log_sd);

/// Two-variable extension I/sigma = Y x^delta phi^gamma, to report the role of
/// the participation rate explicitly rather than folding it into Y.
struct FitPhi {
  double delta = 0.0;
  double gamma = 0.0;
  double Y = 0.0;
};

[[nodiscard]] FitPhi fit_with_phi(const std::vector<Observation>& obs, const FitConfig& cfg);

}  // namespace impact
