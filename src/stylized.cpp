#include <impact/stylized.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>
#include <vector>

namespace impact {
namespace {

/// Slope of log y on log x over the points where both are positive.
double loglog_slope(const std::vector<double>& xs, const std::vector<double>& ys) {
  double sx = 0.0;
  double sy = 0.0;
  double sxx = 0.0;
  double sxy = 0.0;
  double n = 0.0;
  for (std::size_t i = 0; i < xs.size(); ++i) {
    if (!(xs[i] > 0.0) || !(ys[i] > 0.0)) {
      continue;
    }
    const double lx = std::log(xs[i]);
    const double ly = std::log(ys[i]);
    sx += lx;
    sy += ly;
    sxx += lx * lx;
    sxy += lx * ly;
    n += 1.0;
  }
  if (n < 2.0) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  const double denom = n * sxx - sx * sx;
  if (std::abs(denom) < 1e-300) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  return (n * sxy - sx * sy) / denom;
}

}  // namespace

double sign_autocorrelation_exponent(const Tape& tape, const int lag_min, const int lag_max) {
  if (lag_min < 1 || lag_max <= lag_min) {
    throw std::invalid_argument("sign_autocorrelation_exponent: need 1 <= lag_min < lag_max");
  }
  const std::size_t n = tape.size();
  if (n < static_cast<std::size_t>(lag_max) * 4) {
    throw std::runtime_error("sign_autocorrelation_exponent: tape is too short for this lag range");
  }

  // Signs only, with the drift removed: a tape with more buys than sells would
  // otherwise show a constant positive correlation at every lag.
  std::vector<double> eps;
  eps.reserve(n);
  double sum = 0.0;
  for (const auto& trade : tape) {
    if (trade.sign == 0) {
      continue;  // silent placeholders carry no side
    }
    const auto s = static_cast<double>(trade.sign);
    eps.push_back(s);
    sum += s;
  }
  if (eps.size() < static_cast<std::size_t>(lag_max) * 4) {
    throw std::runtime_error("sign_autocorrelation_exponent: too few signed trades");
  }
  const double mean = sum / static_cast<double>(eps.size());
  for (auto& value : eps) {
    value -= mean;
  }

  // Lags are taken on a geometric ladder: a log-log fit wants its points spread
  // evenly in log, and every integer lag out to lag_max would weight the
  // longest lags almost exclusively while costing far more.
  std::vector<double> lags;
  std::vector<double> corr;
  for (double l = lag_min; l <= static_cast<double>(lag_max) + 0.5; l *= 1.3) {
    const auto lag = static_cast<std::size_t>(std::llround(l));
    if (!lags.empty() && static_cast<std::size_t>(lags.back()) == lag) {
      continue;
    }
    double acc = 0.0;
    const std::size_t count = eps.size() - lag;
    for (std::size_t i = 0; i < count; ++i) {
      acc += eps[i] * eps[i + lag];
    }
    lags.push_back(static_cast<double>(lag));
    corr.push_back(acc / static_cast<double>(count));
  }
  return -loglog_slope(lags, corr);
}

double size_tail_exponent(const std::vector<Metaorder>& metaorders, const double tail_fraction,
                          const std::int64_t n_min) {
  if (!(tail_fraction > 0.0 && tail_fraction <= 1.0)) {
    throw std::invalid_argument("size_tail_exponent: tail_fraction must lie in (0,1]");
  }
  std::vector<double> sizes;
  sizes.reserve(metaorders.size());
  for (const auto& mo : metaorders) {
    if (mo.n_children >= n_min) {
      sizes.push_back(static_cast<double>(mo.n_children));
    }
  }
  if (sizes.size() < 20) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  std::sort(sizes.begin(), sizes.end(), std::greater<>());

  auto k = static_cast<std::size_t>(tail_fraction * static_cast<double>(sizes.size()));
  k = std::clamp<std::size_t>(k, 10, sizes.size() - 1);

  // Hill: 1/mu = mean of log(x_i / x_k) over the k largest.
  const double threshold = sizes[k];
  if (!(threshold > 0.0)) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  double acc = 0.0;
  for (std::size_t i = 0; i < k; ++i) {
    acc += std::log(sizes[i] / threshold);
  }
  const double inverse = acc / static_cast<double>(k);
  return inverse > 0.0 ? 1.0 / inverse : std::numeric_limits<double>::quiet_NaN();
}

LmfCheck lmf_check(const Tape& tape, const std::vector<Metaorder>& metaorders, const int lag_min,
                   const int lag_max, const double tail_fraction, const std::int64_t n_min) {
  LmfCheck out;
  out.n_metaorders = static_cast<std::int64_t>(metaorders.size());
  out.gamma = sign_autocorrelation_exponent(tape, lag_min, lag_max);
  out.mu = size_tail_exponent(metaorders, tail_fraction, n_min);
  out.predicted_gamma = out.mu - 1.0;
  out.residual = out.gamma - out.predicted_gamma;
  return out;
}

}  // namespace impact
