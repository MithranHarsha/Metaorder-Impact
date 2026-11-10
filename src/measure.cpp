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

std::vector<ProfilePoint> execution_profile(const Tape&, const std::vector<Metaorder>&,
                                            const std::vector<DayStats>&, int) {
  throw std::logic_error("execution_profile: not implemented yet");
}

std::vector<ProfilePoint> decay_profile(const Tape&, const std::vector<Metaorder>&,
                                        const std::vector<DayStats>&, int, double) {
  throw std::logic_error("decay_profile: not implemented yet");
}

}  // namespace impact
