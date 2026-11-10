#include <impact/estimate.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <stdexcept>
#include <vector>

namespace impact {
namespace {

struct Accumulator {
  double sum_x = 0.0;
  double sum_y = 0.0;
  std::int64_t count = 0;
};

/// Logarithmic bin edges over the usable range of x.
std::vector<double> bin_edges(const std::vector<Observation>& obs, const FitConfig& cfg) {
  if (cfg.n_bins < 1) {
    throw std::invalid_argument("FitConfig::n_bins must be at least 1");
  }

  double lo = cfg.x_min;
  double hi = cfg.x_max;
  if (!(lo > 0.0) || !(hi > lo)) {
    lo = std::numeric_limits<double>::infinity();
    hi = 0.0;
    for (const auto& o : obs) {
      if (o.x > 0.0) {
        lo = std::min(lo, o.x);
        hi = std::max(hi, o.x);
      }
    }
    if (!std::isfinite(lo) || !(hi > lo)) {
      throw std::runtime_error("bin_edges: no positive spread in Q/V");
    }
    if (cfg.x_min > 0.0) {
      lo = cfg.x_min;
    }
    if (cfg.x_max > 0.0) {
      hi = cfg.x_max;
    }
  }

  const double log_lo = std::log(lo);
  const double log_hi = std::log(hi);
  const auto n = static_cast<std::size_t>(cfg.n_bins);
  std::vector<double> edges(n + 1);
  for (std::size_t i = 0; i <= n; ++i) {
    edges[i] = log_lo + (log_hi - log_lo) * static_cast<double>(i) / static_cast<double>(n);
  }
  return edges;
}

/// Index of the bin holding x, or -1 if outside the range.
std::ptrdiff_t bin_of(const double x, const std::vector<double>& edges) {
  if (!(x > 0.0)) {
    return -1;
  }
  const double lx = std::log(x);
  if (lx < edges.front() || lx > edges.back()) {
    return -1;
  }
  const std::size_t n = edges.size() - 1;
  const double span = edges.back() - edges.front();
  auto idx = static_cast<std::ptrdiff_t>(static_cast<double>(n) * (lx - edges.front()) / span);
  idx = std::clamp<std::ptrdiff_t>(idx, 0, static_cast<std::ptrdiff_t>(n) - 1);
  return idx;
}

std::vector<Bin> finalise(const std::vector<Accumulator>& acc) {
  std::vector<Bin> bins;
  bins.reserve(acc.size());
  for (const auto& a : acc) {
    if (a.count == 0) {
      continue;
    }
    Bin b;
    b.count = a.count;
    b.x_mean = a.sum_x / static_cast<double>(a.count);
    b.y_mean = a.sum_y / static_cast<double>(a.count);
    bins.push_back(b);
  }
  return bins;
}

/// Weighted least squares of log y on log x. Weights are bin counts, so a bin
/// averaging many metaorders counts for more. Bins with a non-positive mean
/// impact carry no information on a log scale and are skipped - which is itself
/// worth watching, because at small Q/V the mean impact is dominated by noise
/// and bins start dropping out.
bool wls_loglog(const std::vector<Bin>& bins, double& delta, double& prefactor,
                std::int64_t& used) {
  double sw = 0.0;
  double sx = 0.0;
  double sy = 0.0;
  double sxx = 0.0;
  double sxy = 0.0;
  used = 0;
  for (const auto& b : bins) {
    if (b.count == 0 || !(b.x_mean > 0.0) || !(b.y_mean > 0.0)) {
      continue;
    }
    const double w = static_cast<double>(b.count);
    const double lx = std::log(b.x_mean);
    const double ly = std::log(b.y_mean);
    sw += w;
    sx += w * lx;
    sy += w * ly;
    sxx += w * lx * lx;
    sxy += w * lx * ly;
    ++used;
  }
  if (used < 2) {
    return false;
  }
  const double denom = sw * sxx - sx * sx;
  if (std::abs(denom) < 1e-300) {
    return false;
  }
  delta = (sw * sxy - sx * sy) / denom;
  prefactor = std::exp((sy - delta * sx) / sw);
  return true;
}

double percentile(std::vector<double>& v, const double p) {
  if (v.empty()) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  std::sort(v.begin(), v.end());
  const double pos = p / 100.0 * static_cast<double>(v.size() - 1);
  const auto lo = static_cast<std::size_t>(std::floor(pos));
  const auto hi = static_cast<std::size_t>(std::ceil(pos));
  const double frac = pos - static_cast<double>(lo);
  return v[lo] * (1.0 - frac) + v[hi] * frac;
}

}  // namespace

std::vector<Bin> bin_logspace(const std::vector<Observation>& obs, const FitConfig& cfg) {
  const auto edges = bin_edges(obs, cfg);
  std::vector<Accumulator> acc(edges.size() - 1);
  for (const auto& o : obs) {
    const auto idx = bin_of(o.x, edges);
    if (idx < 0) {
      continue;
    }
    auto& a = acc[static_cast<std::size_t>(idx)];
    a.sum_x += o.x;
    a.sum_y += o.y;
    ++a.count;
  }
  return finalise(acc);
}

Fit fit_loglog(const std::vector<Bin>& bins) {
  Fit fit;
  std::int64_t used = 0;
  if (!wls_loglog(bins, fit.delta, fit.Y, used)) {
    throw std::runtime_error("fit_loglog: fewer than two bins with positive mean impact");
  }
  for (const auto& b : bins) {
    fit.n_obs += b.count;
  }
  fit.delta_lo = fit.delta;
  fit.delta_hi = fit.delta;
  fit.Y_lo = fit.Y;
  fit.Y_hi = fit.Y;
  return fit;
}

Fit fit_nonlinear(const std::vector<Bin>& bins) {
  // For a fixed delta the prefactor is linear, so Y has a closed form and only
  // delta needs searching. Golden section over a bracket wide enough to contain
  // both the square root and the linear answer, with no log transform - so bins
  // with a negative mean impact still count, unlike the log-log fit.
  const auto sse = [&bins](const double delta) {
    double num = 0.0;
    double den = 0.0;
    for (const auto& b : bins) {
      if (b.count == 0 || !(b.x_mean > 0.0)) {
        continue;
      }
      const double w = static_cast<double>(b.count);
      const double xd = std::pow(b.x_mean, delta);
      num += w * xd * b.y_mean;
      den += w * xd * xd;
    }
    const double y_hat = den > 0.0 ? num / den : 0.0;
    double err = 0.0;
    for (const auto& b : bins) {
      if (b.count == 0 || !(b.x_mean > 0.0)) {
        continue;
      }
      const double w = static_cast<double>(b.count);
      const double r = b.y_mean - y_hat * std::pow(b.x_mean, delta);
      err += w * r * r;
    }
    return std::pair{err, y_hat};
  };

  double a = -0.5;
  double b = 2.5;
  const double inv_phi = 0.6180339887498949;
  double c = b - (b - a) * inv_phi;
  double d = a + (b - a) * inv_phi;
  for (int i = 0; i < 200 && (b - a) > 1e-10; ++i) {
    if (sse(c).first < sse(d).first) {
      b = d;
    } else {
      a = c;
    }
    c = b - (b - a) * inv_phi;
    d = a + (b - a) * inv_phi;
  }

  const double delta = 0.5 * (a + b);
  const auto [err, y_hat] = sse(delta);
  (void)err;

  Fit fit;
  fit.delta = delta;
  fit.Y = y_hat;
  fit.delta_lo = delta;
  fit.delta_hi = delta;
  fit.Y_lo = y_hat;
  fit.Y_hi = y_hat;
  for (const auto& bin : bins) {
    fit.n_obs += bin.count;
  }
  return fit;
}

Fit bootstrap_by_day(const std::vector<Observation>& obs, const FitConfig& cfg) {
  if (obs.empty()) {
    throw std::runtime_error("bootstrap_by_day: no observations");
  }

  const auto edges = bin_edges(obs, cfg);
  const std::size_t n_bins = edges.size() - 1;

  // Collapse each session into its own per-bin sums once. A bootstrap replicate
  // is then just adding up the sums of the sampled sessions - O(days * bins)
  // instead of re-binning millions of metaorders 500 times over.
  std::int32_t max_day = 0;
  for (const auto& o : obs) {
    max_day = std::max(max_day, o.day);
  }
  const auto n_days_total = static_cast<std::size_t>(max_day) + 1;

  std::vector<Accumulator> per_day(n_days_total * n_bins);
  std::vector<char> day_used(n_days_total, 0);
  for (const auto& o : obs) {
    const auto idx = bin_of(o.x, edges);
    if (idx < 0) {
      continue;
    }
    const auto d = static_cast<std::size_t>(o.day);
    auto& a = per_day[d * n_bins + static_cast<std::size_t>(idx)];
    a.sum_x += o.x;
    a.sum_y += o.y;
    ++a.count;
    day_used[d] = 1;
  }

  std::vector<std::size_t> days;
  for (std::size_t d = 0; d < n_days_total; ++d) {
    if (day_used[d] != 0) {
      days.push_back(d);
    }
  }
  if (days.empty()) {
    throw std::runtime_error("bootstrap_by_day: no observations fell inside the fit range");
  }

  const auto aggregate = [&](const std::vector<std::size_t>& chosen) {
    std::vector<Accumulator> acc(n_bins);
    for (const std::size_t d : chosen) {
      for (std::size_t b = 0; b < n_bins; ++b) {
        const auto& src = per_day[d * n_bins + b];
        if (src.count == 0) {
          continue;
        }
        acc[b].sum_x += src.sum_x;
        acc[b].sum_y += src.sum_y;
        acc[b].count += src.count;
      }
    }
    return finalise(acc);
  };

  // Point estimate from the full sample; the resamples only set the interval.
  Fit fit = fit_loglog(aggregate(days));
  fit.n_days = static_cast<std::int64_t>(days.size());
  fit.n_boot = cfg.n_boot;

  if (cfg.n_boot <= 0) {
    return fit;
  }

  std::mt19937_64 rng(cfg.seed == 0 ? 0xc0ffeeULL : cfg.seed);
  std::uniform_int_distribution<std::size_t> pick(0, days.size() - 1);

  std::vector<double> deltas;
  std::vector<double> prefactors;
  deltas.reserve(static_cast<std::size_t>(cfg.n_boot));
  prefactors.reserve(static_cast<std::size_t>(cfg.n_boot));

  std::vector<std::size_t> chosen(days.size());
  for (std::int32_t r = 0; r < cfg.n_boot; ++r) {
    for (auto& d : chosen) {
      d = days[pick(rng)];
    }
    const auto bins = aggregate(chosen);
    double delta = 0.0;
    double prefactor = 0.0;
    std::int64_t used = 0;
    if (wls_loglog(bins, delta, prefactor, used)) {
      deltas.push_back(delta);
      prefactors.push_back(prefactor);
    }
  }

  if (deltas.size() < 2) {
    return fit;  // CIs stay at the point estimate rather than inventing a width
  }

  fit.delta_lo = percentile(deltas, 2.5);
  fit.delta_hi = percentile(deltas, 97.5);
  fit.Y_lo = percentile(prefactors, 2.5);
  fit.Y_hi = percentile(prefactors, 97.5);
  return fit;
}

FitPhi fit_with_phi(const std::vector<Observation>& obs, const FitConfig& cfg) {
  // Two-variable version: bin jointly in (Q/V, phi) and regress log y on both
  // logs, so the participation rate is reported explicitly rather than averaged
  // away. The propagator predicts a phi dependence that real data shows only
  // weakly, so gamma is a diagnostic worth carrying.
  const auto edges = bin_edges(obs, cfg);
  const std::size_t n_x = edges.size() - 1;
  constexpr std::size_t kPhiBins = 5;

  double phi_lo = std::numeric_limits<double>::infinity();
  double phi_hi = 0.0;
  for (const auto& o : obs) {
    if (o.phi > 0.0) {
      phi_lo = std::min(phi_lo, o.phi);
      phi_hi = std::max(phi_hi, o.phi);
    }
  }
  if (!std::isfinite(phi_lo) || !(phi_hi > phi_lo)) {
    throw std::runtime_error("fit_with_phi: no spread in participation rate");
  }

  struct Cell {
    double sum_x = 0.0;
    double sum_phi = 0.0;
    double sum_y = 0.0;
    std::int64_t count = 0;
  };
  std::vector<Cell> cells(n_x * kPhiBins);

  const double log_phi_lo = std::log(phi_lo);
  const double log_phi_span = std::log(phi_hi) - log_phi_lo;
  for (const auto& o : obs) {
    const auto ix = bin_of(o.x, edges);
    if (ix < 0 || !(o.phi > 0.0)) {
      continue;
    }
    auto ip = static_cast<std::ptrdiff_t>(static_cast<double>(kPhiBins) *
                                          (std::log(o.phi) - log_phi_lo) / log_phi_span);
    ip = std::clamp<std::ptrdiff_t>(ip, 0, static_cast<std::ptrdiff_t>(kPhiBins) - 1);
    auto& cell = cells[static_cast<std::size_t>(ix) * kPhiBins + static_cast<std::size_t>(ip)];
    cell.sum_x += o.x;
    cell.sum_phi += o.phi;
    cell.sum_y += o.y;
    ++cell.count;
  }

  // Weighted normal equations for log y = log Y + delta*log x + gamma*log phi.
  double sw = 0.0;
  double s1 = 0.0;
  double s2 = 0.0;
  double s11 = 0.0;
  double s22 = 0.0;
  double s12 = 0.0;
  double sy = 0.0;
  double s1y = 0.0;
  double s2y = 0.0;
  int used = 0;
  for (const auto& cell : cells) {
    if (cell.count == 0) {
      continue;
    }
    const double n = static_cast<double>(cell.count);
    const double y = cell.sum_y / n;
    if (!(y > 0.0)) {
      continue;
    }
    const double w = n;
    const double u1 = std::log(cell.sum_x / n);
    const double u2 = std::log(cell.sum_phi / n);
    const double ly = std::log(y);
    sw += w;
    s1 += w * u1;
    s2 += w * u2;
    s11 += w * u1 * u1;
    s22 += w * u2 * u2;
    s12 += w * u1 * u2;
    sy += w * ly;
    s1y += w * u1 * ly;
    s2y += w * u2 * ly;
    ++used;
  }
  if (used < 3) {
    throw std::runtime_error("fit_with_phi: too few usable (Q/V, phi) cells");
  }

  // Solve the 3x3 system by Cramer's rule.
  const double a11 = sw;
  const double a12 = s1;
  const double a13 = s2;
  const double a22 = s11;
  const double a23 = s12;
  const double a33 = s22;
  const double det = a11 * (a22 * a33 - a23 * a23) - a12 * (a12 * a33 - a23 * a13) +
                     a13 * (a12 * a23 - a22 * a13);
  if (std::abs(det) < 1e-300) {
    throw std::runtime_error("fit_with_phi: singular design");
  }
  const double b1 = sy;
  const double b2 = s1y;
  const double b3 = s2y;

  const double det_c = b1 * (a22 * a33 - a23 * a23) - a12 * (b2 * a33 - a23 * b3) +
                       a13 * (b2 * a23 - a22 * b3);
  const double det_d = a11 * (b2 * a33 - a23 * b3) - b1 * (a12 * a33 - a23 * a13) +
                       a13 * (a12 * b3 - b2 * a13);
  const double det_g = a11 * (a22 * b3 - b2 * a23) - a12 * (a12 * b3 - b2 * a13) +
                       b1 * (a12 * a23 - a22 * a13);

  FitPhi out;
  out.Y = std::exp(det_c / det);
  out.delta = det_d / det;
  out.gamma = det_g / det;
  return out;
}

}  // namespace impact
