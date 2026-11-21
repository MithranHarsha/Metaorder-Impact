#include <impact/sim/latent_book.hpp>

#include <impact/detail/random.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace impact::sim {
namespace {

void require(const bool condition, const std::string& message) {
  if (!condition) {
    throw std::invalid_argument("sim::latent_book: " + message);
  }
}

/// One group's latent book, in displacement coordinates: the group is treated
/// as a buyer, so positive is above the starting price and the sign is applied
/// when the contribution is written out. Positive cell values are latent demand
/// and negative latent supply, and the two outermost cells are held at the
/// far-field linear values, which is what makes the book locally linear and the
/// impact a square root.
///
/// Diffusion is solved implicitly, so the grid can be as fine as the impact
/// scale demands with no stability limit on D.
class GroupBook {
 public:
  GroupBook(const std::int32_t cells, const double step, const double slope,
            const double diffusivity)
      : h_(step),
        n_(static_cast<std::size_t>(cells) + 1),
        half_(static_cast<std::size_t>(cells) / 2),
        slope_(slope),
        r_(diffusivity / (step * step)),
        cell_(n_, 0.0),
        c_prime_(n_, 0.0),
        d_prime_(n_, 0.0),
        ask_cell_(half_ + 1) {
    if (n_ < 7) {
      throw std::invalid_argument("sim::latent_book: grid_cells must be at least 6");
    }
    const double b = 1.0 + 2.0 * r_;
    const double a = -r_;
    c_prime_[1] = -r_ / b;
    for (std::size_t i = 2; i + 1 < n_; ++i) {
      c_prime_[i] = -r_ / (b - a * c_prime_[i - 1]);
    }
    for (std::size_t j = 0; j < n_; ++j) {
      cell_[j] = -slope_ * offset(j) * h_;
    }
  }

  /// Consume `qty` of latent supply, from the cheapest ask upward, and return
  /// the level the last unit executed at.
  double eat(const double qty) {
    double need = qty;
    std::size_t j = ask_cell_;
    double last = level(j);
    while (need > 0.0 && j + 1 < n_) {
      const double available = -cell_[j];
      if (!(available > 0.0)) {
        ++j;
        continue;
      }
      if (available >= need) {
        last = level(j) + (need / available) * h_;
        cell_[j] += need;
        ask_cell_ = j;
        return last;
      }
      need -= available;
      cell_[j] = 0.0;
      last = level(j) + h_;
      ++j;
      ask_cell_ = j;
    }
    throw std::runtime_error(
        "sim::latent_book: a group consumed its whole grid; raise grid_span_in_impacts");
  }

  /// One implicit diffusion step of one trade of time.
  void diffuse() {
    if (!(r_ > 0.0)) {
      return;
    }
    const double b = 1.0 + 2.0 * r_;
    const double a = -r_;
    const std::size_t last = n_ - 2;
    d_prime_[1] = (cell_[1] + r_ * cell_[0]) / b;
    for (std::size_t i = 2; i <= last; ++i) {
      const double rhs = cell_[i] + (i == last ? r_ * cell_[n_ - 1] : 0.0);
      d_prime_[i] = (rhs - a * d_prime_[i - 1]) / (b - a * c_prime_[i - 1]);
    }
    cell_[last] = d_prime_[last];
    for (std::size_t i = last; i-- > 1;) {
      cell_[i] = d_prime_[i] - c_prime_[i] * cell_[i + 1];
    }
  }

  /// Where latent demand gives way to latent supply: the mid-quote.
  ///
  /// Found as the level maximising the cumulative signed volume, which is the
  /// same point as the sign change of the density but reached by an integral
  /// rather than by a scan. That matters: implicit diffusion spreads a trace of
  /// negative density arbitrarily far below the hole, because the heat kernel
  /// has infinite support, so "the first cell whose value is negative" can sit
  /// a long way below the real edge and under-report the price by a factor of
  /// two. An integral criterion is immune to those traces.
  [[nodiscard]] double crossing() const {
    double running = 0.0;
    double best = -std::numeric_limits<double>::infinity();
    std::size_t at = 0;
    for (std::size_t j = 0; j < n_; ++j) {
      running += cell_[j];
      if (running > best) {
        best = running;
        at = j;
      }
    }
    // Interpolate between the straddling densities where they are resolved.
    if (at + 1 < n_) {
      const double d0 = cell_[at] / h_;
      const double d1 = cell_[at + 1] / h_;
      if (d0 > 0.0 && d1 < 0.0) {
        return level(at) + h_ * d0 / (d0 - d1);
      }
    }
    return level(at);
  }

 private:
  [[nodiscard]] double offset(const std::size_t j) const {
    return (static_cast<double>(j) - static_cast<double>(half_)) * h_;
  }
  [[nodiscard]] double level(const std::size_t j) const { return offset(j); }

  double h_;
  std::size_t n_;
  std::size_t half_;
  double slope_;
  double r_;
  std::vector<double> cell_;
  std::vector<double> c_prime_;
  std::vector<double> d_prime_;
  /// Lowest cell this group has not yet eaten through. Carried rather than
  /// rediscovered, because after diffusion the sign of a cell no longer marks
  /// the edge of the hole.
  std::size_t ask_cell_ = 0;
};

/// One group of trades priced by a single book: a planted metaorder, or a lone
/// noise trade.
struct Group {
  std::vector<std::int64_t> indices;
  std::int8_t sign = 0;
  double Q = 0.0;
};

std::vector<Group> collect_groups(const Tape& tape) {
  std::vector<Group> groups;
  std::unordered_map<std::int64_t, std::size_t> where;
  for (std::size_t i = 0; i < tape.size(); ++i) {
    const Trade& trade = tape[i];
    if (trade.sign == 0 || !(trade.qty > 0.0)) {
      continue;  // a silent placeholder moves the clock and nothing else
    }
    if (trade.true_metaorder == kNoMetaorder) {
      groups.push_back(
          Group{{static_cast<std::int64_t>(i)}, trade.sign, trade.qty});
      continue;
    }
    const auto [it, inserted] = where.try_emplace(trade.true_metaorder, groups.size());
    if (inserted) {
      groups.push_back(Group{{}, trade.sign, 0.0});
    }
    Group& g = groups[it->second];
    g.indices.push_back(static_cast<std::int64_t>(i));
    g.Q += trade.qty;
  }
  return groups;
}

}  // namespace

FlowParams default_latent_flow() {
  FlowParams f;
  // One book per group costs O(grid) per trade of that group's life, so
  // Simulator B runs on more, shorter sessions with smaller metaorders than
  // Simulator A. The exponent does not care, and both arms see the same tape.
  f.trade_rate = 1.0;
  f.metaorder_rate = 0.1;
  f.child_tail_mu = 1.5;
  f.child_min = 2;
  f.child_max = 100;
  f.phi_min = 0.10;
  f.phi_max = 0.30;
  f.vol_log_sd = 1.0;
  f.n_days = 300;
  f.seconds_per_day = 1200.0;
  return f;
}

double isolated_book_impact(const LatentBookParams& params, const double Q) {
  if (!(Q > 0.0)) {
    return 0.0;
  }
  return std::sqrt(2.0 * Q / params.latent_liquidity);
}

void apply_book_price_path(const LatentBookParams& params, Tape& tape,
                           LatentBookSummary* const summary) {
  require(params.latent_liquidity > 0.0, "latent_liquidity must be positive");
  require(params.diffusivity >= 0.0, "diffusivity must be non-negative");
  require(params.grid_cells >= 6, "grid_cells must be at least 6");
  require(params.grid_span_in_impacts > 1.0, "grid_span_in_impacts must exceed 1");
  require(params.decay_spans >= 0.0, "decay_spans must be non-negative");
  require(params.initial_price > 0.0, "initial_price must be positive");
  if (tape.empty()) {
    return;
  }

  const std::size_t n = tape.size();
  std::vector<double> displacement(n, 0.0);
  const auto groups = collect_groups(tape);

  std::int64_t steps = 0;
  double sum_peak = 0.0;
  double sum_held = 0.0;

  for (const Group& g : groups) {
    if (g.indices.empty() || !(g.Q > 0.0)) {
      continue;
    }
    const double scale = isolated_book_impact(params, g.Q);
    const double half_span = params.grid_span_in_impacts * scale;
    const double step = 2.0 * half_span / static_cast<double>(params.grid_cells);
    GroupBook book(params.grid_cells, step, params.latent_liquidity, params.diffusivity);

    const auto first = static_cast<std::size_t>(g.indices.front());
    const auto last = static_cast<std::size_t>(g.indices.back());
    const auto span = static_cast<double>(last - first + 1);
    const auto follow =
        static_cast<std::size_t>(std::llround(params.decay_spans * span));
    const std::size_t end = std::min(n - 1, last + follow);

    // While the group is still trading, the price it moves to is the level its
    // last unit executed at, which the consumption itself reports exactly. Once
    // it stops, the price retreats as the hole heals, and the healing is read
    // off the book's own mid-quote as a displacement from where it stood at the
    // final child - so the two regimes join continuously and the decay comes
    // from the diffusion rather than from a formula.
    std::size_t next_child = 0;
    double value = 0.0;
    double peak = 0.0;
    double executed_level = 0.0;
    double crossing_at_end = 0.0;
    bool finished = false;
    for (std::size_t i = first; i <= end; ++i) {
      bool traded = false;
      while (next_child < g.indices.size() &&
             static_cast<std::size_t>(g.indices[next_child]) == i) {
        executed_level = book.eat(tape[i].qty);
        ++next_child;
        traded = true;
      }
      book.diffuse();
      ++steps;

      if (params.price_rule == LatentBookParams::PriceRule::MidPrice) {
        value = book.crossing();
      } else if (!finished) {
        value = executed_level;
      } else {
        value = executed_level + (book.crossing() - crossing_at_end);
      }
      if (traded && next_child == g.indices.size()) {
        finished = true;
        crossing_at_end = book.crossing();
      }
      peak = std::max(peak, value);
      displacement[i] += static_cast<double>(g.sign) * value;
    }
    // Held constant past the follow window; see the note in the header.
    for (std::size_t i = end + 1; i < n; ++i) {
      displacement[i] += static_cast<double>(g.sign) * value;
    }
    sum_peak += peak;
    sum_held += value;
  }

  std::mt19937_64 rng(params.flow.seed == 0 ? 0x9e3779b9ULL : params.flow.seed * 2654435761ULL);
  detail::Gaussian news;
  const double log_p0 = std::log(params.initial_price);
  double cumulative = 0.0;
  double previous = 0.0;
  double worst_return = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    if (params.sigma_xi > 0.0) {
      cumulative += news(rng, 0.0, params.sigma_xi);
    }
    const double log_price = log_p0 + cumulative + displacement[i];
    if (i > 0) {
      worst_return = std::max(worst_return, std::abs(log_price - previous));
    }
    previous = log_price;
    tape[i].price = std::exp(log_price);
  }

  if (summary != nullptr) {
    summary->n_groups = static_cast<std::int64_t>(groups.size());
    summary->book_steps = steps;
    summary->max_abs_log_return = worst_return;
    summary->permanent_share = sum_peak > 0.0 ? sum_held / sum_peak : 0.0;
  }
}

Tape simulate(const LatentBookParams& params, LatentBookSummary* const summary) {
  FlowSummary flow_summary;
  Tape tape = generate_flow(params.flow, &flow_summary);

  const double mean_qty =
      std::exp(params.flow.vol_log_mean + 0.5 * params.flow.vol_log_sd * params.flow.vol_log_sd);

  LatentBookSummary local;
  apply_book_price_path(params, tape, &local);
  local.flow = flow_summary;
  local.single_trade_impact = isolated_book_impact(params, mean_qty);
  local.largest_impact =
      isolated_book_impact(params, static_cast<double>(params.flow.child_max) * mean_qty);
  if (summary != nullptr) {
    *summary = local;
  }
  return tape;
}

}  // namespace impact::sim
