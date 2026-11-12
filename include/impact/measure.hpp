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

/// Normalisation per intraday bin rather than per session.
///
/// Eq. 1 divides by a whole session's volume and range, but both follow a
/// strong intraday profile - volume is several times higher at the open and
/// close than in the middle - so a metaorder's Q/V_D depends on when it ran as
/// well as on how large it was. 2502.16246 and 2606.24019 both normalise on
/// roughly fifteen-minute bins instead, and this is that, carried as a
/// robustness arm against the daily version.
///
/// Bins are equal slices of each session's own observed span, so the arm does
/// not need to be told when a session starts or how long it is. The bootstrap
/// unit stays the session: Observation::day is still the session index, because
/// bins within a day share a price path and resampling them independently would
/// understate the error bars.
struct IntradayStats {
  int bins_per_session = 1;
  std::vector<DayStats> cells;         ///< indexed by day * bins_per_session + bin
  std::vector<std::int64_t> first_ts;  ///< per session, the first trade's timestamp
  std::vector<std::int64_t> bin_ns;    ///< per session, the width of one bin

  /// Which bin of its session a timestamp falls in, clamped to the range.
  /// Returns -1 if the session has no trades.
  [[nodiscard]] int bin_of(std::int32_t day, std::int64_t ts_ns) const;

  /// The normalisation cell for a timestamp, or nullptr if there is none.
  [[nodiscard]] const DayStats* cell_for(std::int32_t day, std::int64_t ts_ns) const;
};

[[nodiscard]] IntradayStats intraday_stats(const Tape& tape, int bins_per_session);

/// measure(), with sigma and V taken from the bin the metaorder started in.
/// A metaorder that runs past the end of its bin is still normalised by the bin
/// it started in, which is the same no-look-ahead rule the daily version uses.
[[nodiscard]] std::vector<Observation> measure_intraday(
    const std::vector<Metaorder>& metaorders, const IntradayStats& stats,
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
