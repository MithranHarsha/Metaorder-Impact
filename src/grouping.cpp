#include <impact/grouping.hpp>
#include <impact/reconstruct.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <vector>

namespace impact {
namespace {

/// Truncated Pareto on [a, b] with P(S > s) ~ s^-mu, sampled by inversion.
/// Same law the flow generator draws child counts from, which is the point: the
/// proxy is handed the market's own size distribution.
double sample_size(std::mt19937_64& rng, const double a, const double b, const double mu) {
  std::uniform_real_distribution<double> unit(0.0, 1.0);
  const double a_pow = std::pow(a, -mu);
  const double b_pow = std::pow(b, -mu);
  return std::pow(a_pow - unit(rng) * (a_pow - b_pow), -1.0 / mu);
}

/// One open proxy metaorder on one side.
struct Open {
  bool active = false;
  Children indices;
  std::int64_t remaining = 0;
  std::size_t last_index = 0;
  std::int64_t last_ts = 0;
};

}  // namespace

std::vector<Metaorder> group_size_proxy(const Tape& tape, const SizeProxyParams& params,
                                        ChildIndices* const children) {
  if (!(params.size_tail_mu > 0.0)) {
    throw std::invalid_argument("group_size_proxy: size_tail_mu must be positive");
  }
  if (params.size_min < 1 || params.size_max < params.size_min) {
    throw std::invalid_argument("group_size_proxy: need 1 <= size_min <= size_max");
  }
  if (children != nullptr) {
    children->clear();
  }

  std::vector<Metaorder> out;
  if (tape.empty()) {
    return out;
  }

  std::mt19937_64 rng(params.seed == 0 ? 0x6a09e667ULL : params.seed);
  std::int64_t next_id = 0;
  Open buy;
  Open sell;

  const auto close = [&](Open& open) {
    if (!open.active) {
      return;
    }
    open.active = false;
    Metaorder mo;
    if (finalise_metaorder(tape, open.indices, next_id, &mo)) {
      ++next_id;
      out.push_back(mo);
      if (children != nullptr) {
        children->push_back(open.indices);
      }
    }
    open.indices.clear();
  };

  const auto too_far = [&](const Open& open, const std::size_t i) {
    if (params.max_gap_trades > 0 &&
        static_cast<std::int64_t>(i - open.last_index) > params.max_gap_trades) {
      return true;
    }
    if (params.max_gap_s > 0.0) {
      const double gap = static_cast<double>(tape[i].ts_ns - open.last_ts) * 1.0e-9;
      if (gap > params.max_gap_s) {
        return true;
      }
    }
    return false;
  };

  std::int32_t current_day = tape.front().day;
  for (std::size_t i = 0; i < tape.size(); ++i) {
    if (tape[i].day != current_day) {
      close(buy);   // a metaorder never spans a session
      close(sell);
      current_day = tape[i].day;
    }
    if (tape[i].sign == 0) {
      continue;
    }
    Open& open = tape[i].sign > 0 ? buy : sell;

    if (open.active && too_far(open, i)) {
      close(open);
    }
    if (!open.active) {
      open.active = true;
      open.remaining = std::clamp(
          static_cast<std::int64_t>(std::llround(sample_size(
              rng, static_cast<double>(params.size_min), static_cast<double>(params.size_max),
              params.size_tail_mu))),
          params.size_min, params.size_max);
      open.indices.clear();
    }

    open.indices.push_back(static_cast<std::int64_t>(i));
    open.last_index = i;
    open.last_ts = tape[i].ts_ns;
    if (--open.remaining <= 0) {
      close(open);
    }
  }
  close(buy);
  close(sell);

  return out;
}

std::vector<Metaorder> group_dominant_runs(const Tape& tape, const DominantRunParams& params,
                                           ChildIndices* const children) {
  if (!(params.bin_seconds > 0.0)) {
    throw std::invalid_argument("group_dominant_runs: bin_seconds must be positive");
  }
  if (children != nullptr) {
    children->clear();
  }

  std::vector<Metaorder> out;
  if (tape.empty()) {
    return out;
  }

  const auto bin_ns = static_cast<std::int64_t>(params.bin_seconds * 1.0e9);
  std::int64_t next_id = 0;

  // An open run of consecutive bins that agree on which side dominated.
  std::int8_t run_sign = 0;
  std::int64_t run_bins = 0;
  Children run_indices;

  const auto close_run = [&]() {
    if (run_sign != 0 && run_bins >= params.min_bins && !run_indices.empty()) {
      Metaorder mo;
      if (finalise_metaorder(tape, run_indices, next_id, &mo)) {
        ++next_id;
        out.push_back(mo);
        if (children != nullptr) {
          children->push_back(run_indices);
        }
      }
    }
    run_sign = 0;
    run_bins = 0;
    run_indices.clear();
  };

  std::size_t i = 0;
  while (i < tape.size()) {
    const std::int32_t day = tape[i].day;
    const std::int64_t session_start = tape[i].ts_ns;
    std::int64_t bin_end = session_start + bin_ns;

    while (i < tape.size() && tape[i].day == day) {
      // Collect one bin.
      const std::size_t bin_begin = i;
      while (i < tape.size() && tape[i].day == day && tape[i].ts_ns < bin_end) {
        ++i;
      }
      const std::size_t bin_stop = i;
      bin_end += bin_ns;
      if (bin_begin == bin_stop) {
        continue;  // an empty bin carries no side and does not break a run
      }

      double net = 0.0;
      for (std::size_t k = bin_begin; k < bin_stop; ++k) {
        net += static_cast<double>(tape[k].sign) * tape[k].qty;
      }
      const std::int8_t dominant = net > 0.0   ? static_cast<std::int8_t>(1)
                                   : net < 0.0 ? static_cast<std::int8_t>(-1)
                                               : static_cast<std::int8_t>(0);
      if (dominant == 0) {
        close_run();
        continue;
      }
      if (run_sign != 0 && dominant != run_sign) {
        close_run();
      }
      run_sign = dominant;
      ++run_bins;
      for (std::size_t k = bin_begin; k < bin_stop; ++k) {
        if (tape[k].sign == dominant) {
          run_indices.push_back(static_cast<std::int64_t>(k));
        }
      }
    }
    close_run();  // a metaorder never spans a session
  }
  close_run();

  return out;
}

}  // namespace impact
