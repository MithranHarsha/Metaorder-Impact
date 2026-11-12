#include <impact/measure.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace impact {

std::vector<DayStats> day_stats(const Tape& tape) {
  if (tape.empty()) {
    return {};
  }

  std::int32_t max_day = 0;
  for (const auto& trade : tape) {
    max_day = std::max(max_day, trade.day);
  }

  // Dense in the day index, so lookup from a metaorder is O(1). Days with no
  // trades keep n_trades == 0 and are skipped downstream.
  std::vector<DayStats> days(static_cast<std::size_t>(max_day) + 1);
  std::vector<double> high(days.size(), 0.0);
  std::vector<double> low(days.size(), 0.0);

  for (std::size_t i = 0; i < days.size(); ++i) {
    days[i].day = static_cast<std::int32_t>(i);
  }

  for (const auto& trade : tape) {
    const auto d = static_cast<std::size_t>(trade.day);
    auto& stats = days[d];
    if (stats.n_trades == 0) {
      stats.first_price = trade.price;
      high[d] = trade.price;
      low[d] = trade.price;
    } else {
      high[d] = std::max(high[d], trade.price);
      low[d] = std::min(low[d], trade.price);
    }
    stats.volume += trade.qty;
    ++stats.n_trades;
  }

  // sigma_D is the intraday RANGE over the session's first price, exactly as
  // Maitrier et al. eq. 1 defines it - not a standard deviation of returns.
  // See notes/method.md s1: any Y we report is tied to this choice.
  for (std::size_t i = 0; i < days.size(); ++i) {
    if (days[i].n_trades > 0 && days[i].first_price > 0.0) {
      days[i].sigma = (high[i] - low[i]) / days[i].first_price;
    }
  }

  return days;
}

std::vector<Observation> measure(const std::vector<Metaorder>& metaorders,
                                 const std::vector<DayStats>& days,
                                 const MeasureFilters& filters) {
  std::vector<Observation> out;
  out.reserve(metaorders.size());

  for (const auto& mo : metaorders) {
    if (mo.crosses_day && filters.drop_crossing_day) {
      continue;
    }
    if (mo.n_children < filters.min_children) {
      continue;
    }
    if (mo.duration_s < filters.min_duration_s) {
      continue;
    }
    if (mo.day < 0 || static_cast<std::size_t>(mo.day) >= days.size()) {
      continue;
    }

    // No look-ahead: both normalisers come from the metaorder's own session.
    const auto& day = days[static_cast<std::size_t>(mo.day)];
    if (day.n_trades == 0 || day.volume <= 0.0 || day.sigma <= 0.0) {
      continue;
    }

    Observation obs;
    obs.x = mo.Q / day.volume;
    obs.y = mo.impact() / day.sigma;
    obs.phi = mo.phi;
    obs.duration_s = mo.duration_s;
    obs.n_children = mo.n_children;
    obs.day = mo.day;
    if (!(obs.x > 0.0) || !std::isfinite(obs.y)) {
      continue;
    }
    out.push_back(obs);
  }

  return out;
}

namespace {

/// Accumulator for one profile bin: enough to report a mean and its standard
/// error without keeping every observation.
struct ProfileBin {
  double sum_z = 0.0;
  double sum_y = 0.0;
  double sum_y_sq = 0.0;
  std::int64_t count = 0;
};

std::vector<ProfilePoint> finalise(const std::vector<ProfileBin>& bins) {
  std::vector<ProfilePoint> out;
  out.reserve(bins.size());
  for (const auto& b : bins) {
    if (b.count == 0) {
      continue;
    }
    const auto n = static_cast<double>(b.count);
    ProfilePoint pt;
    pt.count = b.count;
    pt.z = b.sum_z / n;
    pt.mean_I = b.sum_y / n;
    if (b.count > 1) {
      const double var = std::max(0.0, b.sum_y_sq / n - pt.mean_I * pt.mean_I);
      pt.stderr_I = std::sqrt(var / (n - 1.0));
    }
    out.push_back(pt);
  }
  return out;
}

/// Shared gate: a metaorder has to be measurable at all, have enough children
/// for a profile to mean something, and sit inside the requested size window.
/// Returns the day record, or nullptr if the metaorder is unusable.
const DayStats* usable(const Metaorder& mo, const std::vector<DayStats>& days,
                       const ProfileConfig& cfg) {
  if (mo.crosses_day || mo.n_children < cfg.min_children || mo.first_index <= 0) {
    return nullptr;
  }
  if (mo.day < 0 || static_cast<std::size_t>(mo.day) >= days.size()) {
    return nullptr;
  }
  const DayStats& day = days[static_cast<std::size_t>(mo.day)];
  if (day.n_trades == 0 || !(day.volume > 0.0) || !(day.sigma > 0.0) || !(mo.Q > 0.0)) {
    return nullptr;
  }
  const double x = mo.Q / day.volume;
  if (cfg.x_min > 0.0 && x < cfg.x_min) {
    return nullptr;
  }
  if (cfg.x_max > 0.0 && x > cfg.x_max) {
    return nullptr;
  }
  return &day;
}

void check_shapes(const std::vector<Metaorder>& metaorders, const ChildIndices& children,
                  const ProfileConfig& cfg) {
  if (children.size() != metaorders.size()) {
    throw std::invalid_argument(
        "profile: children must be the child-index list that built these metaorders");
  }
  if (cfg.n_bins < 1) {
    throw std::invalid_argument("ProfileConfig::n_bins must be at least 1");
  }
}

}  // namespace

int IntradayStats::bin_of(const std::int32_t day, const std::int64_t ts_ns) const {
  if (day < 0 || static_cast<std::size_t>(day) >= first_ts.size()) {
    return -1;
  }
  const auto d = static_cast<std::size_t>(day);
  if (bin_ns[d] <= 0) {
    return -1;
  }
  const std::int64_t offset = ts_ns - first_ts[d];
  if (offset < 0) {
    return 0;
  }
  const auto bin = static_cast<int>(offset / bin_ns[d]);
  return std::min(bin, bins_per_session - 1);
}

const DayStats* IntradayStats::cell_for(const std::int32_t day, const std::int64_t ts_ns) const {
  const int bin = bin_of(day, ts_ns);
  if (bin < 0) {
    return nullptr;
  }
  const auto index = static_cast<std::size_t>(day) * static_cast<std::size_t>(bins_per_session) +
                     static_cast<std::size_t>(bin);
  if (index >= cells.size()) {
    return nullptr;
  }
  return &cells[index];
}

IntradayStats intraday_stats(const Tape& tape, const int bins_per_session) {
  if (bins_per_session < 1) {
    throw std::invalid_argument("intraday_stats: bins_per_session must be at least 1");
  }
  IntradayStats out;
  out.bins_per_session = bins_per_session;
  if (tape.empty()) {
    return out;
  }

  std::int32_t max_day = 0;
  for (const auto& trade : tape) {
    max_day = std::max(max_day, trade.day);
  }
  const auto n_days = static_cast<std::size_t>(max_day) + 1;
  const auto n_bins = static_cast<std::size_t>(bins_per_session);

  // A session's bin width comes from its own observed span, so nothing has to
  // be told how long a trading day is - which also keeps this working on a
  // crypto tape, where it is the whole UTC day, and on an equity one, where it
  // is not.
  out.first_ts.assign(n_days, 0);
  out.bin_ns.assign(n_days, 0);
  std::vector<std::int64_t> last_ts(n_days, 0);
  std::vector<char> seen(n_days, 0);
  for (const auto& trade : tape) {
    const auto d = static_cast<std::size_t>(trade.day);
    if (seen[d] == 0) {
      seen[d] = 1;
      out.first_ts[d] = trade.ts_ns;
      last_ts[d] = trade.ts_ns;
    } else {
      out.first_ts[d] = std::min(out.first_ts[d], trade.ts_ns);
      last_ts[d] = std::max(last_ts[d], trade.ts_ns);
    }
  }
  for (std::size_t d = 0; d < n_days; ++d) {
    const std::int64_t span = last_ts[d] - out.first_ts[d];
    // A session with no span still needs a positive width so every trade lands
    // in bin 0 rather than being dropped.
    out.bin_ns[d] = std::max<std::int64_t>(1, span / bins_per_session + 1);
  }

  out.cells.assign(n_days * n_bins, DayStats{});
  std::vector<double> high(out.cells.size(), 0.0);
  std::vector<double> low(out.cells.size(), 0.0);
  for (std::size_t d = 0; d < n_days; ++d) {
    for (std::size_t b = 0; b < n_bins; ++b) {
      out.cells[d * n_bins + b].day = static_cast<std::int32_t>(d);
    }
  }

  for (const auto& trade : tape) {
    const int bin = out.bin_of(trade.day, trade.ts_ns);
    if (bin < 0) {
      continue;
    }
    const std::size_t index =
        static_cast<std::size_t>(trade.day) * n_bins + static_cast<std::size_t>(bin);
    auto& cell = out.cells[index];
    if (cell.n_trades == 0) {
      cell.first_price = trade.price;
      high[index] = trade.price;
      low[index] = trade.price;
    } else {
      high[index] = std::max(high[index], trade.price);
      low[index] = std::min(low[index], trade.price);
    }
    cell.volume += trade.qty;
    ++cell.n_trades;
  }

  // sigma is the RANGE over the bin's first price, the same definition eq. 1
  // uses for a session - only the window changes.
  for (std::size_t i = 0; i < out.cells.size(); ++i) {
    if (out.cells[i].n_trades > 0 && out.cells[i].first_price > 0.0) {
      out.cells[i].sigma = (high[i] - low[i]) / out.cells[i].first_price;
    }
  }
  return out;
}

std::vector<Observation> measure_intraday(const std::vector<Metaorder>& metaorders,
                                          const IntradayStats& stats,
                                          const MeasureFilters& filters) {
  std::vector<Observation> out;
  out.reserve(metaorders.size());
  for (const auto& mo : metaorders) {
    if (mo.crosses_day && filters.drop_crossing_day) {
      continue;
    }
    if (mo.n_children < filters.min_children || mo.duration_s < filters.min_duration_s) {
      continue;
    }
    const DayStats* cell = stats.cell_for(mo.day, mo.start_ts_ns);
    if (cell == nullptr || cell->n_trades == 0 || !(cell->volume > 0.0) ||
        !(cell->sigma > 0.0)) {
      continue;
    }
    Observation obs;
    obs.x = mo.Q / cell->volume;
    obs.y = mo.impact() / cell->sigma;
    obs.phi = mo.phi;
    obs.duration_s = mo.duration_s;
    obs.n_children = mo.n_children;
    obs.day = mo.day;  // the bootstrap unit stays the session
    if (!(obs.x > 0.0) || !std::isfinite(obs.y)) {
      continue;
    }
    out.push_back(obs);
  }
  return out;
}

std::vector<ProfilePoint> execution_profile(const Tape& tape,
                                            const std::vector<Metaorder>& metaorders,
                                            const ChildIndices& children,
                                            const std::vector<DayStats>& days,
                                            const ProfileConfig& cfg) {
  check_shapes(metaorders, children, cfg);
  const auto n_bins = static_cast<std::size_t>(cfg.n_bins);
  std::vector<ProfileBin> bins(n_bins);

  for (std::size_t k = 0; k < metaorders.size(); ++k) {
    const Metaorder& mo = metaorders[k];
    const DayStats* day = usable(mo, days, cfg);
    if (day == nullptr || children[k].empty()) {
      continue;
    }

    const double log_p_start =
        std::log(tape[static_cast<std::size_t>(mo.first_index) - 1].price);
    const double sign = static_cast<double>(mo.sign);
    double executed = 0.0;

    for (const std::int64_t idx : children[k]) {
      if (idx < 0 || static_cast<std::size_t>(idx) >= tape.size()) {
        continue;
      }
      const auto i = static_cast<std::size_t>(idx);
      executed += tape[i].qty;
      const double z = std::min(1.0, executed / mo.Q);
      const double y = sign * (std::log(tape[i].price) - log_p_start) / day->sigma;
      if (!std::isfinite(y)) {
        continue;
      }
      auto bin = static_cast<std::size_t>(z * static_cast<double>(n_bins));
      if (bin >= n_bins) {
        bin = n_bins - 1;
      }
      bins[bin].sum_z += z;
      bins[bin].sum_y += y;
      bins[bin].sum_y_sq += y * y;
      ++bins[bin].count;
    }
  }

  return finalise(bins);
}

std::vector<ProfilePoint> decay_profile(const Tape& tape,
                                        const std::vector<Metaorder>& metaorders,
                                        const ChildIndices& children,
                                        const std::vector<DayStats>& days,
                                        const ProfileConfig& cfg) {
  check_shapes(metaorders, children, cfg);
  if (!(cfg.z_max > 1.0)) {
    throw std::invalid_argument("ProfileConfig::z_max must exceed 1 for a decay profile");
  }
  const auto n_bins = static_cast<std::size_t>(cfg.n_bins);
  std::vector<ProfileBin> bins(n_bins);

  for (std::size_t k = 0; k < metaorders.size(); ++k) {
    const Metaorder& mo = metaorders[k];
    const DayStats* day = usable(mo, days, cfg);
    if (day == nullptr) {
      continue;
    }

    const double log_p_start =
        std::log(tape[static_cast<std::size_t>(mo.first_index) - 1].price);
    const double sign = static_cast<double>(mo.sign);
    const auto span = static_cast<double>(mo.last_index - mo.first_index + 1);
    if (!(span > 0.0)) {
      continue;
    }

    for (std::size_t b = 0; b < n_bins; ++b) {
      const double frac = (static_cast<double>(b) + 0.5) / static_cast<double>(n_bins);
      const double z = 1.0 + (cfg.z_max - 1.0) * frac;
      const auto offset = static_cast<std::int64_t>(std::llround((z - 1.0) * span));
      const std::int64_t idx = mo.last_index + offset;
      if (idx < 0 || static_cast<std::size_t>(idx) >= tape.size()) {
        continue;
      }
      const double y =
          sign * (std::log(tape[static_cast<std::size_t>(idx)].price) - log_p_start) /
          day->sigma;
      if (!std::isfinite(y)) {
        continue;
      }
      bins[b].sum_z += z;
      bins[b].sum_y += y;
      bins[b].sum_y_sq += y * y;
      ++bins[b].count;
    }
  }

  return finalise(bins);
}

}  // namespace impact
