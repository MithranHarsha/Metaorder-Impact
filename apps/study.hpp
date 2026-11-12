#pragma once

// Shared plumbing for the study binaries: fit one arm of a comparison, and
// write a table. Nothing here computes a result - it only removes the
// boilerplate that would otherwise be copied into every app.

#include <impact/estimate.hpp>
#include <impact/measure.hpp>
#include <impact/reconstruct.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ios>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace study {

/// One fitted arm of a comparison, with the diagnostics worth carrying next to
/// the exponent.
struct Arm {
  impact::Fit fit;
  std::int64_t n_metaorders = 0;
  double mean_children = 0.0;
  double mean_duration_s = 0.0;
  double mean_log_x = 0.0;
  double sd_log_x = 0.0;
};

inline Arm summarise(const std::vector<impact::Observation>& obs,
                     const std::vector<impact::Metaorder>& metaorders,
                     const impact::FitConfig& cfg) {
  Arm arm;
  arm.fit = impact::bootstrap_by_day(obs, cfg);
  arm.n_metaorders = static_cast<std::int64_t>(metaorders.size());

  std::int64_t children = 0;
  double duration = 0.0;
  for (const auto& mo : metaorders) {
    children += mo.n_children;
    duration += mo.duration_s;
  }
  if (!metaorders.empty()) {
    const auto n = static_cast<double>(metaorders.size());
    arm.mean_children = static_cast<double>(children) / n;
    arm.mean_duration_s = duration / n;
  }

  // Spread of the size variable inside the fit window: two runs that an analyst
  // could not tell apart have to agree on this, not just on the exponent.
  double sum = 0.0;
  double sum_sq = 0.0;
  std::int64_t count = 0;
  for (const auto& o : obs) {
    if (!(o.x > 0.0)) {
      continue;
    }
    if (cfg.x_min > 0.0 && o.x < cfg.x_min) {
      continue;
    }
    if (cfg.x_max > 0.0 && o.x > cfg.x_max) {
      continue;
    }
    const double lx = std::log(o.x);
    sum += lx;
    sum_sq += lx * lx;
    ++count;
  }
  if (count > 1) {
    const auto n = static_cast<double>(count);
    arm.mean_log_x = sum / n;
    arm.sd_log_x = std::sqrt(std::max(0.0, sum_sq / n - arm.mean_log_x * arm.mean_log_x));
  }
  return arm;
}

inline Arm fit_arm(const std::vector<impact::Metaorder>& metaorders,
                   const std::vector<impact::DayStats>& days, const impact::FitConfig& cfg,
                   const impact::MeasureFilters& filters = {}) {
  const auto obs = impact::measure(metaorders, days, filters);
  return summarise(obs, metaorders, cfg);
}

/// Quantile of the size variable over a set of observations.
inline double quantile_x(std::vector<impact::Observation> obs, const double q) {
  if (obs.empty()) {
    return 0.0;
  }
  const auto k = static_cast<std::size_t>(q * static_cast<double>(obs.size() - 1));
  std::nth_element(obs.begin(), obs.begin() + static_cast<std::ptrdiff_t>(k), obs.end(),
                   [](const impact::Observation& a, const impact::Observation& b) {
                     return a.x < b.x;
                   });
  return obs[k].x;
}

struct Window {
  double lo = 0.0;
  double hi = 0.0;
};

/// The band of Q/V_D where both populations actually live.
///
/// Reconstructed metaorders are short and never reach the top of the oracle's
/// range, so fitting each arm over its own support compares two different parts
/// of the same curve and reports the difference as a bias. Both arms are always
/// fitted over this window instead.
inline Window matched_window(const std::vector<impact::Observation>& a,
                             const std::vector<impact::Observation>& b, const double q_lo = 0.10,
                             const double q_hi = 0.90) {
  Window w;
  w.lo = std::max(quantile_x(a, q_lo), quantile_x(b, q_lo));
  w.hi = std::min(quantile_x(a, q_hi), quantile_x(b, q_hi));
  if (!(w.hi > w.lo)) {
    throw std::runtime_error("study::matched_window: the two arms do not overlap in Q/V_D");
  }
  return w;
}

inline const char* freq_name(const impact::FreqDist f) {
  return f == impact::FreqDist::Homogeneous ? "homogeneous" : "power_law";
}

inline const char* estimator_name(const impact::Estimator e) {
  switch (e) {
    case impact::Estimator::BinnedLogLog:
      return "binned_loglog";
    case impact::Estimator::BinnedNls:
      return "binned_nls";
    case impact::Estimator::UnbinnedLogLog:
      return "unbinned_loglog";
    case impact::Estimator::UnbinnedNls:
      return "unbinned_nls";
  }
  return "unknown";
}

/// A table of strings written out as CSV. Every number a figure draws goes
/// through one of these, so the figure scripts never compute anything.
class Table {
 public:
  explicit Table(std::vector<std::string> header) : header_(std::move(header)) {}

  class Row {
   public:
    explicit Row(Table& table) : table_(table) {}
    Row& operator<<(const std::string& s) {
      cells_.push_back(s);
      return *this;
    }
    Row& operator<<(const char* s) { return *this << std::string(s); }
    Row& operator<<(const double v) {
      std::ostringstream os;
      os << std::setprecision(10) << v;
      return *this << os.str();
    }
    Row& operator<<(const std::int64_t v) { return *this << std::to_string(v); }
    Row& operator<<(const int v) { return *this << std::to_string(v); }
    Row& operator<<(const bool v) { return *this << std::string(v ? "1" : "0"); }
    ~Row() { table_.push(std::move(cells_)); }

   private:
    Table& table_;
    std::vector<std::string> cells_;
  };

  Row row() { return Row(*this); }

  void push(std::vector<std::string> cells) {
    if (cells.size() != header_.size()) {
      throw std::invalid_argument("study::Table: row has " + std::to_string(cells.size()) +
                                  " cells but the header has " +
                                  std::to_string(header_.size()));
    }
    rows_.push_back(std::move(cells));
  }

  void write(const std::filesystem::path& path) const {
    std::ofstream out(path);
    for (std::size_t i = 0; i < header_.size(); ++i) {
      out << quote(header_[i]) << (i + 1 < header_.size() ? ',' : '\n');
    }
    for (const auto& r : rows_) {
      for (std::size_t i = 0; i < r.size(); ++i) {
        out << quote(r[i]) << (i + 1 < r.size() ? ',' : '\n');
      }
    }
  }

  [[nodiscard]] std::size_t size() const { return rows_.size(); }

 private:
  /// A settings label like "N=4,homogeneous" carries a comma, which without
  /// quoting shifts every later column of that row by one and silently
  /// corrupts the file. Found the hard way.
  [[nodiscard]] static std::string quote(const std::string& cell) {
    if (cell.find_first_of(",\"\n") == std::string::npos) {
      return cell;
    }
    std::string out = "\"";
    for (const char c : cell) {
      if (c == '"') {
        out += '"';
      }
      out += c;
    }
    out += '"';
    return out;
  }

  std::vector<std::string> header_;
  std::vector<std::vector<std::string>> rows_;
};

}  // namespace study
