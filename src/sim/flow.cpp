#include <impact/sim/flow.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace impact::sim {
namespace {

/// Truncated Pareto on [a, b] with P(N > n) ~ n^-mu, sampled by inversion.
double sample_truncated_pareto(std::mt19937_64& rng, const double a, const double b,
                               const double mu) {
  std::uniform_real_distribution<double> unit(0.0, 1.0);
  const double a_pow = std::pow(a, -mu);
  const double b_pow = std::pow(b, -mu);
  const double u = unit(rng);
  return std::pow(a_pow - u * (a_pow - b_pow), -1.0 / mu);
}

void require(const bool condition, const std::string& message) {
  if (!condition) {
    throw std::invalid_argument("sim::generate_flow: " + message);
  }
}

}  // namespace

double expected_children(const FlowParams& params) {
  const double a = static_cast<double>(params.child_min);
  const double b = static_cast<double>(params.child_max);
  const double mu = params.child_tail_mu;
  if (b <= a) {
    return a;
  }
  const double a_pow = std::pow(a, -mu);
  const double b_pow = std::pow(b, -mu);
  const double norm = a_pow - b_pow;
  if (norm <= 0.0) {
    return a;
  }
  // E[X] = mu/(a^-mu - b^-mu) * (b^(1-mu) - a^(1-mu))/(1-mu), for mu != 1.
  if (std::abs(mu - 1.0) < 1e-12) {
    return mu / norm * std::log(b / a);
  }
  return mu / norm * (std::pow(b, 1.0 - mu) - std::pow(a, 1.0 - mu)) / (1.0 - mu);
}

double implied_noise_rate(const FlowParams& params) {
  return params.trade_rate - params.metaorder_rate * expected_children(params);
}

Tape generate_flow(const FlowParams& params, FlowSummary* const summary) {
  require(params.trade_rate > 0.0, "trade_rate must be positive");
  require(params.metaorder_rate >= 0.0, "metaorder_rate must be non-negative");
  require(params.n_days > 0, "n_days must be positive");
  require(params.seconds_per_day > 0.0, "seconds_per_day must be positive");
  require(params.child_min >= 1, "child_min must be at least 1");
  require(params.child_max >= params.child_min, "child_max must be >= child_min");
  require(params.phi_min > 0.0 && params.phi_min <= params.phi_max && params.phi_max <= 1.0,
          "need 0 < phi_min <= phi_max <= 1");

  const double noise_rate = implied_noise_rate(params);
  require(noise_rate > 0.0,
          "metaorder flow alone exceeds trade_rate (metaorder_rate * E[n] >= trade_rate); "
          "raise trade_rate or lower metaorder_rate");

  const double horizon = params.seconds_per_day * static_cast<double>(params.n_days);
  const double ns = 1.0e9;

  Tape tape;
  // Expected total trades, plus headroom, to keep reallocation out of the loop.
  tape.reserve(static_cast<std::size_t>(params.trade_rate * horizon * 1.1) + 1024);

  std::mt19937_64 rng(params.seed == 0 ? 0x9e3779b97f4a7c15ULL : params.seed);
  std::exponential_distribution<double> noise_gap(noise_rate);
  std::exponential_distribution<double> meta_gap(params.metaorder_rate);
  std::normal_distribution<double> log_vol(params.vol_log_mean, params.vol_log_sd);
  std::uniform_real_distribution<double> unit(0.0, 1.0);
  std::uniform_real_distribution<double> phi_draw(params.phi_min, params.phi_max);

  // --- Noise traders: a Poisson process of independently signed trades. ---
  for (double t = noise_gap(rng); t < horizon; t += noise_gap(rng)) {
    Trade trade;
    trade.ts_ns = static_cast<std::int64_t>(t * ns);
    trade.qty = std::exp(log_vol(rng));
    trade.sign = unit(rng) < 0.5 ? static_cast<std::int8_t>(1) : static_cast<std::int8_t>(-1);
    trade.true_metaorder = kNoMetaorder;
    tape.push_back(trade);
  }

  // --- Metaorders: Poisson starts, fixed sign, Pareto child count. ---
  std::int64_t n_metaorders = 0;
  std::int64_t n_child_trades = 0;
  if (params.metaorder_rate > 0.0) {
    for (double start = meta_gap(rng); start < horizon; start += meta_gap(rng)) {
      const std::int64_t id = n_metaorders++;
      const auto sign =
          unit(rng) < 0.5 ? static_cast<std::int8_t>(1) : static_cast<std::int8_t>(-1);
      const double phi = phi_draw(rng);
      const double raw = sample_truncated_pareto(rng, static_cast<double>(params.child_min),
                                                 static_cast<double>(params.child_max),
                                                 params.child_tail_mu);
      const auto n_children = std::clamp(static_cast<std::int64_t>(std::llround(raw)),
                                         params.child_min, params.child_max);

      // A child order arrives at rate phi * trade_rate, so the metaorder takes
      // a fraction phi of the flow while it runs: that is what makes phi the
      // participation rate in trade count.
      const double child_rate = phi * params.trade_rate;
      const double mean_gap = 1.0 / child_rate;
      std::exponential_distribution<double> child_gap(child_rate);

      double t = start;
      for (std::int64_t j = 0; j < n_children; ++j) {
        if (j > 0) {
          t += params.child_schedule == ChildSchedule::Poisson ? child_gap(rng) : mean_gap;
        }
        if (t >= horizon) {
          break;  // truncated at the horizon
        }
        Trade trade;
        trade.ts_ns = static_cast<std::int64_t>(t * ns);
        trade.qty = std::exp(log_vol(rng));
        trade.sign = sign;
        trade.true_metaorder = id;
        tape.push_back(trade);
        ++n_child_trades;
      }
    }
  }

  // Stable sort on time alone: generation order is deterministic, so the result
  // is reproducible without carrying a tie-break key through the tape.
  std::stable_sort(tape.begin(), tape.end(),
                   [](const Trade& a, const Trade& b) { return a.ts_ns < b.ts_ns; });

  const std::size_t n = tape.size();

  // Sessions, by clock time.
  const auto day_ns = static_cast<std::int64_t>(params.seconds_per_day * ns);
  for (auto& trade : tape) {
    const auto day = static_cast<std::int32_t>(trade.ts_ns / day_ns);
    trade.day = std::min(day, params.n_days - 1);
  }

  if (summary != nullptr) {
    summary->n_trades = static_cast<std::int64_t>(n);
    summary->n_metaorders = n_metaorders;
    summary->n_child_trades = n_child_trades;
    summary->child_fraction =
        n == 0 ? 0.0 : static_cast<double>(n_child_trades) / static_cast<double>(n);
    summary->noise_rate = noise_rate;
    summary->expected_children = expected_children(params);
    summary->price_seed = rng();
  }

  return tape;
}

}  // namespace impact::sim
