#include <impact/detail/fft.hpp>
#include <impact/sim/propagator.hpp>

#include <impact/detail/random.hpp>

#include <cmath>
#include <random>
#include <stdexcept>
#include <vector>

namespace impact::sim {

double expected_children(const PropagatorParams& params) {
  return expected_children(params.flow());
}

double implied_noise_rate(const PropagatorParams& params) {
  return implied_noise_rate(params.flow());
}

double isolated_peak_impact(const PropagatorParams& params, const std::int64_t n,
                            const double phi) {
  if (n <= 0) {
    return 0.0;
  }
  double acc = 0.0;
  for (std::int64_t m = 0; m < n; ++m) {
    acc += std::pow(params.l0 + static_cast<double>(m) / phi, -params.beta);
  }
  return params.G0 * acc;
}

void apply_price_path(const PropagatorParams& params, Tape& tape,
                     const std::uint64_t news_seed) {
  const std::size_t n = tape.size();
  if (n == 0) {
    return;
  }

  const double vbar = std::exp(params.vol_log_mean + 0.5 * params.vol_log_sd * params.vol_log_sd);

  std::vector<double> flow(n);
  for (std::size_t i = 0; i < n; ++i) {
    const double weight = params.psi == 0.0 ? 1.0 : std::pow(tape[i].qty / vbar, params.psi);
    flow[i] = static_cast<double>(tape[i].sign) * weight;
  }

  const std::size_t kernel_len = std::min(params.kernel_max_lag, n);
  std::vector<double> kernel(kernel_len);
  for (std::size_t l = 0; l < kernel_len; ++l) {
    kernel[l] = params.G0 * std::pow(params.l0 + static_cast<double>(l), -params.beta);
  }

  std::vector<double> log_price = detail::convolve_causal(flow, kernel);
  flow.clear();
  flow.shrink_to_fit();

  const double log_p0 = std::log(params.initial_price);
  std::mt19937_64 rng(news_seed);
  detail::Gaussian news;
  double cumulative_news = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    if (params.sigma_xi > 0.0) {
      cumulative_news += news(rng, 0.0, params.sigma_xi);
    }
    log_price[i] += log_p0 + cumulative_news;
    tape[i].price = std::exp(log_price[i]);
  }
}

Tape simulate(const PropagatorParams& params, SimSummary* const summary) {
  if (!(params.beta > 0.0 && params.beta < 1.0)) {
    throw std::invalid_argument("sim::simulate: beta must lie in (0,1)");
  }
  if (!(params.l0 > 0.0)) {
    throw std::invalid_argument("sim::simulate: l0 must be positive");
  }
  if (!(params.initial_price > 0.0)) {
    throw std::invalid_argument("sim::simulate: initial_price must be positive");
  }
  if (params.kernel_max_lag == 0) {
    throw std::invalid_argument("sim::simulate: kernel_max_lag must be positive");
  }

  FlowSummary flow_summary;
  Tape tape = generate_flow(params.flow(), &flow_summary);
  if (summary != nullptr) {
    *summary = flow_summary;
  }
  if (tape.empty()) {
    return tape;
  }

  apply_price_path(params, tape, flow_summary.price_seed);
  return tape;
}

}  // namespace impact::sim
