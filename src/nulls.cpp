#include <impact/nulls.hpp>

#include <impact/detail/random.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace impact {
namespace {

/// Half-open index ranges of each session, which is the unit every null is
/// applied within: shuffling across sessions would mix normalisations.
std::vector<std::pair<std::size_t, std::size_t>> sessions(const Tape& tape) {
  std::vector<std::pair<std::size_t, std::size_t>> spans;
  for (std::size_t i = 0; i < tape.size(); ++i) {
    if (spans.empty() || tape[i].day != tape[spans.back().first].day) {
      spans.emplace_back(i, i + 1);
    } else {
      spans.back().second = i + 1;
    }
  }
  return spans;
}

void clear_labels(Tape& tape) {
  for (auto& trade : tape) {
    trade.true_metaorder = kNoMetaorder;
  }
}

}  // namespace

Tape shuffle_signs(const Tape& tape, const std::uint64_t seed) {
  Tape out = tape;
  std::mt19937_64 rng(seed == 0 ? 0x1d872b41ULL : seed);
  std::vector<std::int8_t> signs;
  for (const auto& [begin, end] : sessions(out)) {
    signs.clear();
    signs.reserve(end - begin);
    for (std::size_t i = begin; i < end; ++i) {
      signs.push_back(out[i].sign);
    }
    std::shuffle(signs.begin(), signs.end(), rng);
    for (std::size_t i = begin; i < end; ++i) {
      out[i].sign = signs[i - begin];
    }
  }
  clear_labels(out);
  return out;
}

Tape shuffle_chronology(const Tape& tape, const std::uint64_t seed) {
  Tape out = tape;
  std::mt19937_64 rng(seed == 0 ? 0x7f4a7c15ULL : seed);
  std::vector<std::pair<std::int8_t, double>> flow;
  for (const auto& [begin, end] : sessions(out)) {
    flow.clear();
    flow.reserve(end - begin);
    for (std::size_t i = begin; i < end; ++i) {
      flow.emplace_back(out[i].sign, out[i].qty);
    }
    std::shuffle(flow.begin(), flow.end(), rng);
    for (std::size_t i = begin; i < end; ++i) {
      out[i].sign = flow[i - begin].first;
      out[i].qty = flow[i - begin].second;
    }
  }
  clear_labels(out);
  return out;
}

Tape random_walk_prices(const Tape& tape, const std::uint64_t seed) {
  Tape out = tape;
  if (out.size() < 2) {
    return out;
  }

  // Match the per-trade log-return volatility of the real path, so the only
  // thing removed is the correlation between flow and price.
  double sum = 0.0;
  double sum_sq = 0.0;
  std::int64_t count = 0;
  for (std::size_t i = 1; i < out.size(); ++i) {
    if (!(out[i].price > 0.0) || !(out[i - 1].price > 0.0)) {
      continue;
    }
    const double r = std::log(out[i].price / out[i - 1].price);
    sum += r;
    sum_sq += r * r;
    ++count;
  }
  const double mean = count > 0 ? sum / static_cast<double>(count) : 0.0;
  const double var = count > 1 ? sum_sq / static_cast<double>(count) - mean * mean : 0.0;
  const double sd = var > 0.0 ? std::sqrt(var) : 0.0;

  std::mt19937_64 rng(seed == 0 ? 0x5bd1e995ULL : seed);
  detail::Gaussian step;
  double log_price = std::log(out.front().price > 0.0 ? out.front().price : 1.0);
  for (auto& trade : out) {
    log_price += step(rng, 0.0, sd);
    trade.price = std::exp(log_price);
  }
  return out;
}

}  // namespace impact
