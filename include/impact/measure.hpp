#pragma once

#include <impact/types.hpp>

#include <cstdint>
#include <vector>

namespace impact {

/// Filters applied before fitting. Defaults follow the paper; each one is a
/// robustness knob.
struct MeasureFilters {
  std::int64_t min_children = 2;      ///< paper: "more than one child order"
  double min_duration_s = 0.0;        ///< 30.0 for real data, read off the paper's Fig. 3
  bool drop_crossing_day = true;      ///< metaorders never span a session
};

/// V_D, sigma_D and p_0 for every session on the tape (eq. 1).
[[nodiscard]] std::vector<DayStats> day_stats(const Tape& tape);

/// A metaorder paired with the normalisation of the day it started on.
struct Observation {
  double x = 0.0;          ///< Q / V_D
  double y = 0.0;          ///< I / sigma_D
  double phi = 0.0;        ///< participation rate
  double duration_s = 0.0;
  std::int64_t n_children = 0;
  std::int32_t day = 0;    ///< bootstrap resampling unit
};

/// Apply filters and attach same-day normalisation. No look-ahead: sigma and V
/// come from the metaorder's own session only.
[[nodiscard]] std::vector<Observation> measure(const std::vector<Metaorder>& metaorders,
                                               const std::vector<DayStats>& days,
                                               const MeasureFilters& filters);

/// Mean impact as a function of progress through a metaorder (eq. 3), and of
/// time after it ends (eq. 4).
struct ProfilePoint {
  double z = 0.0;        ///< mean executed fraction in [0,1], or mean t/T >= 1 after the end
  double mean_I = 0.0;   ///< mean of eps * (log p - log p_s) / sigma_D
  double stderr_I = 0.0;
  std::int64_t count = 0;
};

struct ProfileConfig {
  int n_bins = 20;
  double z_max = 3.0;              ///< decay_profile only: how far past the end to follow
  std::int64_t min_children = 10;  ///< a profile needs more children than bins to mean anything
  double x_min = 0.0;              ///< restrict to metaorders with Q/V_D in this window
  double x_max = 0.0;              ///< 0 on either end means no limit
};

/// Impact during execution: for each metaorder, the price after each of its own
/// child orders against the fraction of its volume executed by then.
///
/// `mean_I` is the mean of eps * (log p - log p_s) / sigma_D over metaorders,
/// not the mean of each metaorder's path divided by its own final impact. The
/// ratio of means is far better behaved than the mean of ratios here, because
/// individual final impacts are noisy and can be negative; normalise the whole
/// series by its value at z = 1 when drawing it.
///
/// `children` must be the list that built `metaorders`: a reconstructed
/// metaorder's own trades are interleaved with everybody else's and cannot be
/// recovered from its endpoints.
[[nodiscard]] std::vector<ProfilePoint> execution_profile(const Tape& tape,
                                                          const std::vector<Metaorder>& metaorders,
                                                          const ChildIndices& children,
                                                          const std::vector<DayStats>& days,
                                                          const ProfileConfig& cfg);

/// Impact after execution: the same quantity followed past the last child, with
/// lag measured in tape trades scaled by the metaorder's own span, so z = 2 is
/// "one metaorder duration after it finished". Trade count is the clock the
/// propagator kernel uses, so the decay is read in the same units.
[[nodiscard]] std::vector<ProfilePoint> decay_profile(const Tape& tape,
                                                      const std::vector<Metaorder>& metaorders,
                                                      const ChildIndices& children,
                                                      const std::vector<DayStats>& days,
                                                      const ProfileConfig& cfg);

}  // namespace impact
