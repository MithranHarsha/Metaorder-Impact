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

/// Mean impact as a function of executed fraction, for the concave-profile
/// figure (eq. 3) and the post-execution decay figure (eq. 4).
struct ProfilePoint {
  double z = 0.0;        ///< executed fraction in [0,1], or t/T >= 1 after the end
  double mean_I = 0.0;
  double stderr_I = 0.0;
  std::int64_t count = 0;
};

/// Not implemented yet.
[[nodiscard]] std::vector<ProfilePoint> execution_profile(const Tape& tape,
                                                          const std::vector<Metaorder>& metaorders,
                                                          const std::vector<DayStats>& days,
                                                          int n_bins);

/// Not implemented yet.
[[nodiscard]] std::vector<ProfilePoint> decay_profile(const Tape& tape,
                                                       const std::vector<Metaorder>& metaorders,
                                                       const std::vector<DayStats>& days,
                                                       int n_bins, double z_max);

}  // namespace impact
