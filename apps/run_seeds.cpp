// The five-method comparison, repeated on independently seeded markets.
//
// Every other binary in this study reports one market. Their intervals come
// from a day-block bootstrap, which resamples trading days inside that one
// realisation: it says how precisely the exponent is pinned down on the tape
// that exists, not how much the answer would move if the market had come out
// differently. Those are different questions, and the second one is the one a
// reader asks of a ranking. If dominant-side runs beat synthetic trader IDs on
// one tape, the obvious objection is that the gap is the luck of one seed.
//
// So: run the whole comparison on N independent markets and report the spread
// of each method's ratio to the truth across them. A ranking that survives is
// a ranking; one that does not was never there.
//
// Usage: run_seeds [n_seeds] [n_days] [n_boot] [out_dir]
//
// n_boot defaults to 0 here on purpose. Within-market intervals are not what
// this binary measures, and computing them for every method on every seed costs
// most of the runtime for a number reported elsewhere.

#include "methods.hpp"
#include "study.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace {

/// The ratios one (market, method, settings) cell collected across seeds.
struct Cell {
  std::string simulator;
  std::string method;
  std::string settings;
  std::vector<double> ratios;    ///< one per seed where the method was comparable
  std::int32_t n_incomparable = 0;
};

struct Spread {
  double mean = 0.0;
  double sd = 0.0;
  double stderr = 0.0;
  double lo = 0.0;
  double hi = 0.0;
  /// Root mean square distance of the ratio from 1, across markets.
  ///
  /// This is what ranks an estimator, not the mean on its own. A method can
  /// average out at the truth while being useless on any single market, which
  /// is exactly what dominant-side runs over 30 s bins do: a mean ratio near 1
  /// built out of values from -4.4 to 6.9. Squared error charges for that;
  /// the mean alone rewards it.
  double rmse = 0.0;
};

Spread spread_of(const std::vector<double>& xs) {
  Spread s;
  if (xs.empty()) {
    return s;
  }
  const auto n = static_cast<double>(xs.size());
  for (const double x : xs) {
    s.mean += x;
  }
  s.mean /= n;
  if (xs.size() > 1) {
    double sq = 0.0;
    for (const double x : xs) {
      sq += (x - s.mean) * (x - s.mean);
    }
    // n-1: these are a sample of market realisations, not the population.
    s.sd = std::sqrt(sq / (n - 1.0));
    s.stderr = s.sd / std::sqrt(n);
  }
  double sq_err = 0.0;
  for (const double x : xs) {
    sq_err += (x - 1.0) * (x - 1.0);
  }
  s.rmse = std::sqrt(sq_err / n);
  const auto [lo, hi] = std::minmax_element(xs.begin(), xs.end());
  s.lo = *lo;
  s.hi = *hi;
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const std::int32_t n_seeds = argc > 1 ? std::atoi(argv[1]) : 10;
    const std::int32_t n_days = argc > 2 ? std::atoi(argv[2]) : 40;
    const std::int32_t n_boot = argc > 3 ? std::atoi(argv[3]) : 0;
    const std::filesystem::path out_dir = argc > 4 ? argv[4] : "results";
    std::filesystem::create_directories(out_dir);

    if (n_seeds < 2) {
      std::cerr << "run_seeds needs at least 2 seeds to report a spread\n";
      return EXIT_FAILURE;
    }

    study::Table per_seed({"seed", "simulator", "method", "settings", "oracle_delta", "delta",
                           "ratio_to_oracle", "comparable", "n_metaorders"});

    // Insertion-ordered so the summary comes out in the order the methods are
    // declared rather than in whatever order a hash lands them.
    std::vector<std::string> order;
    std::map<std::string, Cell> cells;
    std::map<std::string, std::vector<double>> truths;

    for (std::int32_t seed = 1; seed <= n_seeds; ++seed) {
      std::cout << "seed " << seed << " of " << n_seeds << std::flush;
      for (const auto& market : methods::markets(n_days, static_cast<std::uint64_t>(seed))) {
        const methods::Evaluation ev = methods::evaluate(market, n_boot);
        truths[market.name].push_back(ev.oracle.fit.delta);

        per_seed.row() << seed << market.name << "oracle" << "true labels"
                       << ev.oracle.fit.delta << ev.oracle.fit.delta << 1.0 << true
                       << ev.oracle.n_metaorders;

        for (const auto& s : ev.scored) {
          const double ratio = ev.oracle.fit.delta != 0.0
                                   ? s.arm.fit.delta / ev.oracle.fit.delta
                                   : 0.0;
          per_seed.row() << seed << market.name << s.candidate.method << s.candidate.settings
                         << ev.oracle.fit.delta << s.arm.fit.delta << ratio << s.comparable
                         << s.arm.n_metaorders;

          // The identity shuffle names itself after the number of true labels
          // on the tape, which differs from market to market, so aggregating on
          // the raw settings string would file every seed under its own key and
          // report twenty samples of size one. Its setting is really "N taken
          // from the truth", which is the same choice every time.
          const std::string label =
              s.candidate.method == "identity_shuffle" ? "N from the truth" : s.candidate.settings;
          const std::string key = market.name + "|" + s.candidate.method + "|" + label;
          if (cells.find(key) == cells.end()) {
            order.push_back(key);
            cells[key] = Cell{market.name, s.candidate.method, label, {}, 0};
          }
          if (s.comparable && std::isfinite(ratio)) {
            cells[key].ratios.push_back(ratio);
          } else {
            ++cells[key].n_incomparable;
          }
        }
      }
      std::cout << "  done\n";
    }

    study::Table summary({"simulator", "method", "settings", "n_comparable", "n_incomparable",
                          "mean_ratio", "sd_ratio", "stderr_ratio", "rmse_from_truth",
                          "min_ratio", "max_ratio", "mean_truth"});

    for (const auto& key : order) {
      const Cell& cell = cells.at(key);
      const Spread s = spread_of(cell.ratios);
      const Spread t = spread_of(truths.at(cell.simulator));
      summary.row() << cell.simulator << cell.method << cell.settings
                    << static_cast<std::int64_t>(cell.ratios.size()) << cell.n_incomparable
                    << s.mean << s.sd << s.stderr << s.rmse << s.lo << s.hi << t.mean;
    }

    // --- what it says, in the order a reader wants it: closest to the truth first ---
    for (const auto& simulator : {"propagator", "latent_book"}) {
      const Spread t = spread_of(truths.at(simulator));
      std::cout << "\n=== " << simulator << " ===\n"
                << "true exponent over " << n_seeds << " markets: " << std::fixed
                << std::setprecision(4) << t.mean << " +/- " << t.sd << " (sd), range "
                << t.lo << " to " << t.hi << "\n\n"
                << std::left << std::setw(16) << "method" << std::setw(24) << "settings"
                << std::right << std::setw(8) << "rmse" << std::setw(8) << "mean"
                << std::setw(8) << "sd" << std::setw(8) << "min" << std::setw(8) << "max"
                << "   n\n";

      std::vector<const Cell*> rows;
      for (const auto& key : order) {
        const Cell& cell = cells.at(key);
        if (cell.simulator == simulator && !cell.ratios.empty()) {
          rows.push_back(&cell);
        }
      }
      std::sort(rows.begin(), rows.end(), [](const Cell* a, const Cell* b) {
        return spread_of(a->ratios).rmse < spread_of(b->ratios).rmse;
      });

      for (const Cell* cell : rows) {
        const Spread s = spread_of(cell->ratios);
        std::cout << std::left << std::setw(16) << cell->method << std::setw(24)
                  << cell->settings << std::right << std::fixed << std::setprecision(3)
                  << std::setw(8) << s.rmse << std::setw(8) << s.mean << std::setw(8) << s.sd
                  << std::setw(8) << s.lo << std::setw(8) << s.hi << "   "
                  << cell->ratios.size();
        if (cell->n_incomparable > 0) {
          std::cout << "  (" << cell->n_incomparable << " not comparable)";
        }
        std::cout << '\n';
      }
    }

    per_seed.write(out_dir / "seed_sweep.csv");
    summary.write(out_dir / "seed_summary.csv");
    std::cout << "\nwrote seed_sweep.csv (" << per_seed.size() << " rows) and seed_summary.csv ("
              << summary.size() << " rows)\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_seeds failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
