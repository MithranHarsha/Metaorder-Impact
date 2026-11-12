#include <impact/reconstruct.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace impact {
namespace {

/// Contiguous index range of one trading session on the tape.
struct DaySpan {
  std::int32_t day = 0;
  std::size_t begin = 0;
  std::size_t end = 0;  ///< one past the last index
};

std::vector<DaySpan> day_spans(const Tape& tape) {
  std::vector<DaySpan> spans;
  for (std::size_t i = 0; i < tape.size(); ++i) {
    if (spans.empty() || tape[i].day != spans.back().day) {
      spans.push_back(DaySpan{tape[i].day, i, i + 1});
    } else {
      spans.back().end = i + 1;
    }
  }
  return spans;
}

/// Draw the N trading frequencies from F and return the cumulative
/// probabilities c_i of Algorithm 2, with c_0 = 0 dropped so that
/// upper_bound() on the vector maps U directly to a trader index.
std::vector<double> draw_cumulative(std::mt19937_64& rng, const MappingParams& params) {
  const auto n = static_cast<std::size_t>(params.n_traders);
  std::vector<double> f(n);

  switch (params.freq) {
    case FreqDist::Homogeneous:
      // f == f_0, so every trader is equally likely. The value of f_0 cancels.
      std::fill(f.begin(), f.end(), 1.0);
      break;
    case FreqDist::PowerLaw: {
      // Density P(f) ~ f^-alpha on [f_min, f_max], sampled by inverting the CDF.
      // The paper gives alpha = 2 and never states the support, so f_min and
      // f_max are ours; only their ratio matters, since the f_i are normalised.
      // See notes/method.md s8 Q3.
      std::uniform_real_distribution<double> unit(0.0, 1.0);
      const double a = params.alpha;
      if (std::abs(a - 1.0) < 1e-12) {
        const double log_lo = std::log(params.f_min);
        const double log_hi = std::log(params.f_max);
        for (auto& v : f) {
          v = std::exp(log_lo + unit(rng) * (log_hi - log_lo));
        }
      } else {
        const double lo = std::pow(params.f_min, 1.0 - a);
        const double hi = std::pow(params.f_max, 1.0 - a);
        for (auto& v : f) {
          v = std::pow(lo + unit(rng) * (hi - lo), 1.0 / (1.0 - a));
        }
      }
      break;
    }
  }

  const double total = std::accumulate(f.begin(), f.end(), 0.0);
  if (!(total > 0.0)) {
    throw std::runtime_error("assign_trader_ids: trading frequencies summed to zero");
  }

  std::vector<double> cumulative(n);
  double acc = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    acc += f[i] / total;
    cumulative[i] = acc;
  }
  cumulative.back() = 1.0;  // guard against rounding leaving U above the last edge
  return cumulative;
}

}  // namespace

bool finalise_metaorder(const Tape& tape, const Children& children, const std::int64_t id,
                        Metaorder* const out) {
  if (out == nullptr || children.empty()) {
    return false;
  }
  const auto first = static_cast<std::size_t>(children.front());
  const auto last = static_cast<std::size_t>(children.back());
  // p_s is the price just before the first child, and p_e the price standing
  // after the last one, so both neighbours have to exist on the tape.
  if (first == 0 || last + 1 >= tape.size() || last < first) {
    return false;
  }

  Metaorder mo;
  mo.id = id;
  mo.day = tape[first].day;
  mo.sign = tape[first].sign;
  mo.n_children = static_cast<std::int64_t>(children.size());
  mo.first_index = static_cast<std::int64_t>(first);
  mo.last_index = static_cast<std::int64_t>(last);
  for (const std::int64_t index : children) {
    mo.Q += tape[static_cast<std::size_t>(index)].qty;
  }
  mo.log_p_start = std::log(tape[first - 1].price);
  mo.log_p_end = std::log(tape[last].price);
  mo.start_ts_ns = tape[first].ts_ns;
  mo.duration_s = static_cast<double>(tape[last].ts_ns - tape[first].ts_ns) * 1.0e-9;

  // Realised participation: this metaorder's trades as a share of all trades on
  // the tape over its own span. Measured, not taken from the generator.
  const auto span = static_cast<double>(last - first + 1);
  mo.phi = span > 0.0 ? static_cast<double>(mo.n_children) / span : 0.0;

  // A metaorder straddling a session boundary is flagged, and dropped in
  // measure() if the filter asks for it. The session used for normalisation is
  // always the one the metaorder started in.
  mo.crosses_day = tape[last].day != tape[first].day;

  *out = mo;
  return true;
}

std::vector<Metaorder> oracle_metaorders(const Tape& tape, ChildIndices* const children) {
  if (children != nullptr) {
    children->clear();
  }
  if (tape.empty()) {
    return {};
  }

  std::int64_t max_id = -1;
  for (const auto& trade : tape) {
    max_id = std::max(max_id, trade.true_metaorder);
  }
  if (max_id < 0) {
    return {};  // nothing labelled: a noise-only tape
  }

  const auto n_ids = static_cast<std::size_t>(max_id) + 1;
  std::vector<Metaorder> built(n_ids);
  std::vector<bool> seen(n_ids, false);
  // Child index lists cost more than the metaorders themselves, so they are
  // only built when a caller actually needs to walk inside a metaorder.
  std::vector<Children> per_id;
  if (children != nullptr) {
    per_id.resize(n_ids);
  }

  for (std::size_t i = 0; i < tape.size(); ++i) {
    const auto& trade = tape[i];
    if (trade.true_metaorder == kNoMetaorder) {
      continue;
    }
    const auto id = static_cast<std::size_t>(trade.true_metaorder);
    auto& mo = built[id];
    if (!seen[id]) {
      seen[id] = true;
      mo.id = trade.true_metaorder;
      mo.day = trade.day;
      mo.sign = trade.sign;
      mo.first_index = static_cast<std::int64_t>(i);
    }
    mo.last_index = static_cast<std::int64_t>(i);
    mo.Q += trade.qty;
    ++mo.n_children;
    if (children != nullptr) {
      per_id[id].push_back(static_cast<std::int64_t>(i));
    }
  }

  std::vector<Metaorder> out;
  out.reserve(n_ids);
  for (std::size_t id = 0; id < n_ids; ++id) {
    if (!seen[id]) {
      continue;
    }
    auto mo = built[id];

    // p_s is the price just before the first child, and p_e the price just
    // before the trade immediately following the last child - which is the
    // price standing after the last child. Both endpoints must exist on the
    // tape, so a metaorder opening the tape or closing it is unusable.
    if (mo.first_index == 0 ||
        mo.last_index + 1 >= static_cast<std::int64_t>(tape.size())) {
      continue;
    }

    const auto first = static_cast<std::size_t>(mo.first_index);
    const auto last = static_cast<std::size_t>(mo.last_index);
    mo.log_p_start = std::log(tape[first - 1].price);
    mo.log_p_end = std::log(tape[last].price);
    mo.start_ts_ns = tape[first].ts_ns;
    mo.duration_s =
        static_cast<double>(tape[last].ts_ns - tape[first].ts_ns) * 1.0e-9;

    // Realised participation: this metaorder's trades as a share of all trades
    // on the tape over its own span. Measured, not taken from the generator.
    const auto span = static_cast<double>(last - first + 1);
    mo.phi = span > 0.0 ? static_cast<double>(mo.n_children) / span : 0.0;

    // A metaorder straddling a session boundary is flagged, and dropped in
    // measure() if the filter asks for it. The session used for normalisation
    // is always the one the metaorder started in.
    mo.crosses_day = tape[last].day != tape[first].day;

    out.push_back(mo);
    if (children != nullptr) {
      children->push_back(std::move(per_id[id]));
    }
  }

  return out;
}

std::vector<std::int32_t> shuffled_true_labels(const Tape& tape, const std::uint64_t seed,
                                               std::int32_t* const n_labels) {
  std::vector<std::int32_t> ids(tape.size(), -1);
  std::int32_t widest = 0;
  if (tape.empty()) {
    if (n_labels != nullptr) {
      *n_labels = 1;
    }
    return ids;
  }

  std::mt19937_64 rng(seed == 0 ? 0x2545f4914f6cdd1dULL : seed);
  std::unordered_map<std::int64_t, std::int32_t> dense;
  std::vector<std::int32_t> labels;

  for (const auto& span : day_spans(tape)) {
    dense.clear();
    labels.clear();
    labels.reserve(span.end - span.begin);
    std::int32_t next = 0;

    for (std::size_t i = span.begin; i < span.end; ++i) {
      if (tape[i].true_metaorder == kNoMetaorder) {
        // A noise trade is its own owner: one trade, one identity. Keeping them
        // in the pool is what makes the permuted frequency distribution the
        // real one rather than the metaorders-only one.
        labels.push_back(next++);
        continue;
      }
      const auto [it, inserted] = dense.try_emplace(tape[i].true_metaorder, next);
      if (inserted) {
        ++next;
      }
      labels.push_back(it->second);
    }

    // Owner labels are permuted; times, signs, sizes and prices are untouched.
    std::shuffle(labels.begin(), labels.end(), rng);
    for (std::size_t k = 0; k < labels.size(); ++k) {
      ids[span.begin + k] = labels[k];
    }
    widest = std::max(widest, next);
  }

  if (n_labels != nullptr) {
    *n_labels = std::max(widest, 1);
  }
  return ids;
}

std::vector<std::int32_t> assign_trader_ids(const Tape& tape, const MappingParams& params) {
  if (params.n_traders < 1) {
    throw std::invalid_argument("assign_trader_ids: n_traders must be at least 1");
  }
  if (params.freq == FreqDist::PowerLaw &&
      !(params.f_min > 0.0 && params.f_max >= params.f_min)) {
    throw std::invalid_argument("assign_trader_ids: need 0 < f_min <= f_max for a power law");
  }

  std::vector<std::int32_t> ids(tape.size(), -1);
  if (tape.empty()) {
    return ids;
  }

  const auto n = static_cast<std::size_t>(params.n_traders);
  std::mt19937_64 rng(params.seed == 0 ? 0x5bd1e995ULL : params.seed);
  std::uniform_real_distribution<double> unit(0.0, 1.0);

  std::vector<double> cumulative;
  if (!params.redraw_each_day) {
    cumulative = draw_cumulative(rng, params);
  }

  // Trades are walked in tape order within each session, which is what the
  // paper means by preserving the true chronological order of trades. The
  // mapping never looks at a trade's price, size or true label - only at its
  // position.
  for (const auto& span : day_spans(tape)) {
    if (params.redraw_each_day) {
      cumulative = draw_cumulative(rng, params);
    }

    if (params.sampling == SamplingMode::IidCategorical) {
      for (std::size_t i = span.begin; i < span.end; ++i) {
        const double u = unit(rng);
        const auto it = std::upper_bound(cumulative.begin(), cumulative.end(), u);
        auto idx = static_cast<std::size_t>(std::distance(cumulative.begin(), it));
        if (idx >= n) {
          idx = n - 1;
        }
        ids[i] = static_cast<std::int32_t>(idx);
      }
      continue;
    }

    // FixedQuota: give trader i exactly p_i * n_trades of the session's trades,
    // then shuffle which ones. The paper calls its mapping "sampling without
    // replacement" while printing an iid algorithm; the follow-up paper shows
    // that phrase is about trades being consumed once, not about quotas, so
    // this is a robustness variant and not the baseline. notes/method.md s8 Q1.
    const std::size_t n_trades = span.end - span.begin;
    std::vector<std::size_t> counts(n, 0);
    double previous = 0.0;
    std::size_t assigned = 0;
    for (std::size_t i = 0; i < n; ++i) {
      const double p = cumulative[i] - previous;
      previous = cumulative[i];
      counts[i] = static_cast<std::size_t>(
          std::llround(p * static_cast<double>(n_trades)));
      assigned += counts[i];
    }
    // Rounding leaves the quotas a few short or a few over; settle the
    // difference on the largest quota so the shares stay closest to p_i.
    while (assigned != n_trades) {
      const auto biggest = static_cast<std::size_t>(
          std::distance(counts.begin(), std::max_element(counts.begin(), counts.end())));
      if (assigned > n_trades) {
        if (counts[biggest] == 0) {
          break;
        }
        --counts[biggest];
        --assigned;
      } else {
        ++counts[biggest];
        ++assigned;
      }
    }

    std::vector<std::int32_t> pool;
    pool.reserve(n_trades);
    for (std::size_t i = 0; i < n; ++i) {
      pool.insert(pool.end(), counts[i], static_cast<std::int32_t>(i));
    }
    std::shuffle(pool.begin(), pool.end(), rng);
    for (std::size_t k = 0; k < pool.size() && span.begin + k < span.end; ++k) {
      ids[span.begin + k] = pool[k];
    }
  }

  return ids;
}

std::vector<Metaorder> reconstruct(const Tape& tape, const std::vector<std::int32_t>& trader_ids,
                                   const MappingParams& params, ChildIndices* const children) {
  if (trader_ids.size() != tape.size()) {
    throw std::invalid_argument("reconstruct: trader_ids must be one per trade");
  }
  if (children != nullptr) {
    children->clear();
  }
  std::vector<Metaorder> out;
  if (tape.empty()) {
    return out;
  }
  if (params.n_traders < 1) {
    throw std::invalid_argument("reconstruct: n_traders must be at least 1");
  }

  // An open run of same-signed trades belonging to one synthetic trader.
  struct Run {
    bool open = false;
    std::int8_t sign = 0;
    std::size_t first = 0;
    std::size_t last = 0;
    std::int64_t n_children = 0;
    double Q = 0.0;
    Children indices{};  ///< only filled when the caller asked for them
  };

  std::int64_t next_id = 0;
  const auto close = [&](Run& run) {
    if (!run.open) {
      return;
    }
    run.open = false;

    // p_s is the price just before the first child and p_e the price standing
    // after the last child, so both neighbours have to exist on the tape. A run
    // opening the tape or closing it is unusable, exactly as for the oracle.
    if (run.first == 0 || run.last + 1 >= tape.size()) {
      run.indices.clear();
      return;
    }

    Metaorder mo;
    mo.id = next_id++;
    mo.day = tape[run.first].day;
    mo.sign = run.sign;
    mo.n_children = run.n_children;
    mo.Q = run.Q;
    mo.first_index = static_cast<std::int64_t>(run.first);
    mo.last_index = static_cast<std::int64_t>(run.last);
    mo.crosses_day = tape[run.last].day != tape[run.first].day;
    mo.log_p_start = std::log(tape[run.first - 1].price);
    mo.log_p_end = std::log(tape[run.last].price);
    mo.start_ts_ns = tape[run.first].ts_ns;
    mo.duration_s =
        static_cast<double>(tape[run.last].ts_ns - tape[run.first].ts_ns) * 1.0e-9;
    const auto span = static_cast<double>(run.last - run.first + 1);
    mo.phi = span > 0.0 ? static_cast<double>(run.n_children) / span : 0.0;
    out.push_back(mo);
    if (children != nullptr) {
      children->push_back(std::move(run.indices));
    }
    run.indices.clear();
  };

  const auto n = static_cast<std::int32_t>(params.n_traders);

  if (params.run_scope == RunScope::InTraderStream) {
    // Algorithm 1 sorts by (trader, timestamp) and then takes runs of equal
    // sign, so a run is consecutive within that trader's OWN stream: other
    // traders' trades fall in between and do not break it. Walking the tape
    // once while holding one open run per trader is the same grouping without
    // the sort. notes/method.md s8 Q2.
    std::vector<Run> open(static_cast<std::size_t>(n));
    std::int32_t current_day = tape[0].day;

    for (std::size_t i = 0; i < tape.size(); ++i) {
      if (tape[i].day != current_day) {
        for (auto& run : open) {
          close(run);  // a metaorder never spans a session
        }
        current_day = tape[i].day;
      }
      const std::int32_t trader = trader_ids[i];
      if (trader < 0 || trader >= n || tape[i].sign == 0) {
        continue;  // unassigned, or a silent placeholder trade
      }
      Run& run = open[static_cast<std::size_t>(trader)];
      if (run.open && run.sign == tape[i].sign) {
        run.last = i;
        ++run.n_children;
        run.Q += tape[i].qty;
        if (children != nullptr) {
          run.indices.push_back(static_cast<std::int64_t>(i));
        }
      } else {
        close(run);
        run = Run{true, tape[i].sign, i, i, 1, tape[i].qty, {}};
        if (children != nullptr) {
          run.indices.push_back(static_cast<std::int64_t>(i));
        }
      }
    }
    for (auto& run : open) {
      close(run);
    }
  } else {
    // RunScope::OnTape: any intervening trade by anyone else ends the run. Kept
    // as the alternative reading of the paper's wording; at realistic N it
    // produces almost nothing but singletons, which is the argument against it
    // being what the authors meant.
    Run run;
    std::int32_t current_trader = -1;
    std::int32_t current_day = tape[0].day;

    for (std::size_t i = 0; i < tape.size(); ++i) {
      const std::int32_t trader = trader_ids[i];
      const bool new_day = tape[i].day != current_day;
      if (new_day) {
        close(run);
        current_trader = -1;
        current_day = tape[i].day;
      }
      if (trader < 0 || trader >= n || tape[i].sign == 0) {
        close(run);
        current_trader = -1;
        continue;
      }
      if (run.open && trader == current_trader && run.sign == tape[i].sign) {
        run.last = i;
        ++run.n_children;
        run.Q += tape[i].qty;
        if (children != nullptr) {
          run.indices.push_back(static_cast<std::int64_t>(i));
        }
      } else {
        close(run);
        run = Run{true, tape[i].sign, i, i, 1, tape[i].qty, {}};
        current_trader = trader;
        if (children != nullptr) {
          run.indices.push_back(static_cast<std::int64_t>(i));
        }
      }
    }
    close(run);
  }

  return out;
}

}  // namespace impact
