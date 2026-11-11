// Is the true exponent identifiable from anonymous trades at all?
//
// Two things happen here, both on top of one grid over the kernel exponent and
// the number of synthetic traders.
//
// 1. The published tuning step, carried out. Maitrier et al. choose N to bring
//    the prefactor Y to about 1/2 - "by fine-tuning the number of traders, one
//    may recover the correct prefactor". If N also sets the exponent, then that
//    step picks the exponent at the same time, for a reason that has nothing to
//    do with it. So: for each true exponent, solve for the N their own
//    criterion selects, and report the exponent it then delivers.
//
// 2. Non-identifiability, by exhibition. A sensitivity analysis invites the
//    answer "then choose N carefully". The stronger statement is that no choice
//    helps, and it can be made constructively: find two markets with different
//    true exponents whose reconstructed output an analyst could not tell apart
//    - same fitted exponent inside the bootstrap intervals, same prefactor,
//    same distribution of reconstructed sizes, same counts and durations. If
//    such a pair exists, the exponent is not a function of what anonymous data
//    shows.
//
// Usage: run_identification [n_days] [n_boot] [out_dir]

#include "study.hpp"

#include <impact/sim/propagator.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <vector>

namespace {

constexpr std::size_t kCdfBins = 40;

/// Everything about a run that an analyst with only anonymous trades can see.
struct Fingerprint {
  double delta = 0.0;
  double delta_lo = 0.0;
  double delta_hi = 0.0;
  double Y = 0.0;
  double mean_children = 0.0;
  double mean_duration_s = 0.0;
  double per_day = 0.0;
  std::vector<double> cdf;  ///< empirical CDF of log(Q/V_D) on a shared grid
};

struct Cell {
  double beta = 0.0;
  std::int32_t n_traders = 0;
  std::string freq;
  double oracle_delta = 0.0;
  Fingerprint seen;
};

std::vector<double> size_cdf(const std::vector<impact::Observation>& obs, const double lo,
                            const double hi) {
  std::vector<double> counts(kCdfBins, 0.0);
  const double log_lo = std::log(lo);
  const double span = std::log(hi) - log_lo;
  double total = 0.0;
  for (const auto& o : obs) {
    if (!(o.x >= lo) || !(o.x <= hi)) {
      continue;
    }
    auto bin = static_cast<std::size_t>(static_cast<double>(kCdfBins) *
                                        (std::log(o.x) - log_lo) / span);
    bin = std::min(bin, kCdfBins - 1);
    counts[bin] += 1.0;
    total += 1.0;
  }
  if (total <= 0.0) {
    return counts;
  }
  double running = 0.0;
  for (auto& c : counts) {
    running += c / total;
    c = running;
  }
  return counts;
}

double ks_distance(const std::vector<double>& a, const std::vector<double>& b) {
  double worst = 0.0;
  for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
    worst = std::max(worst, std::abs(a[i] - b[i]));
  }
  return worst;
}

double relative_gap(const double a, const double b) {
  const double scale = std::max(std::abs(a), std::abs(b));
  return scale > 0.0 ? std::abs(a - b) / scale : 0.0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const std::int32_t n_days = argc > 1 ? std::atoi(argv[1]) : 40;
    const std::int32_t n_boot = argc > 2 ? std::atoi(argv[2]) : 150;
    const std::filesystem::path out_dir = argc > 3 ? argv[3] : "results";
    std::filesystem::create_directories(out_dir);

    impact::sim::PropagatorParams base;
    base.n_days = n_days;
    base.seed = 7;
    base.vol_log_sd = 0.0;  // equal volumes: Q is exactly proportional to the child count,
                            // so the size variable carries no measurement error and the
                            // grouping effect is seen on its own

    impact::MappingParams baseline;
    baseline.n_traders = 20;
    baseline.seed = 99;

    // One window for every cell, so the fitted exponents and the size
    // distributions are all comparable. Taken from the middle of the sweep.
    study::Window window;
    {
      auto params = base;
      params.beta = 0.5;
      const impact::Tape tape = impact::sim::simulate(params);
      const auto days = impact::day_stats(tape);
      const auto oracle_obs = impact::measure(impact::oracle_metaorders(tape), days, {});
      const auto ids = impact::assign_trader_ids(tape, baseline);
      const auto recon_obs = impact::measure(impact::reconstruct(tape, ids, baseline), days, {});
      window = study::matched_window(oracle_obs, recon_obs);
    }
    std::cout << "shared fit window: [" << window.lo << ", " << window.hi << "]\n";

    impact::FitConfig full;
    full.n_bins = 12;
    full.n_boot = n_boot;
    full.seed = 3;
    full.x_min = window.lo;
    full.x_max = window.hi;

    impact::FitConfig quick = full;
    quick.n_boot = 0;

    const std::vector<double> betas{0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8};
    const std::vector<std::int32_t> ladder{2,  3,  4,  6,  8,   12,  16,  24,
                                           32, 48, 64, 100, 150, 200, 300, 400};

    std::vector<Cell> cells;
    study::Table grid({"beta", "one_minus_beta", "n_traders", "freq", "oracle_delta",
                       "delta", "delta_lo", "delta_hi", "Y", "ratio_to_oracle", "n_obs",
                       "n_metaorders", "mean_children", "mean_duration_s", "per_day"});
    study::Table tuned({"beta", "one_minus_beta", "freq", "oracle_delta", "oracle_Y", "G0",
                        "tuned_n_traders", "tuned_Y", "tuned_delta", "tuned_delta_lo",
                        "tuned_delta_hi", "ratio_to_oracle", "bracketed"});

    for (const double beta : betas) {
      auto params = base;
      params.beta = beta;

      // Calibrate the kernel so that the TRUE prefactor is about 1/2, which is
      // what it is on real data and what makes the paper's tuning criterion
      // testable at all. Y is invariant under a uniform rescaling of log price,
      // so it is moved by scaling the kernel against the news term rather than
      // by scaling both; that is not linear, so it takes a few passes.
      for (int pass = 0; pass < 4; ++pass) {
        const impact::Tape probe = impact::sim::simulate(params);
        const auto probe_days = impact::day_stats(probe);
        const auto probe_obs =
            impact::measure(impact::oracle_metaorders(probe), probe_days, {});
        const double y = impact::bootstrap_by_day(probe_obs, quick).Y;
        if (!(y > 0.0)) {
          break;
        }
        if (std::abs(std::log(y / 0.5)) < 0.02) {
          break;
        }
        params.G0 *= std::pow(0.5 / y, 0.7);
      }

      const impact::Tape tape = impact::sim::simulate(params);
      const auto days = impact::day_stats(tape);
      const auto oracle_mo = impact::oracle_metaorders(tape);
      const auto oracle_obs = impact::measure(oracle_mo, days, {});
      const study::Arm oracle = study::summarise(oracle_obs, oracle_mo, full);
      const auto sessions = static_cast<double>(std::max<std::int32_t>(n_days, 1));

      // One reconstruction, fitted; used by both analyses.
      const auto evaluate = [&](const std::int32_t n, const impact::FreqDist f,
                                const impact::FitConfig& cfg) {
        auto mapping = baseline;
        mapping.n_traders = n;
        mapping.freq = f;
        const auto ids = impact::assign_trader_ids(tape, mapping);
        const auto mo = impact::reconstruct(tape, ids, mapping);
        const auto obs = impact::measure(mo, days, {});
        const study::Arm arm = study::summarise(obs, mo, cfg);
        Fingerprint fp;
        fp.delta = arm.fit.delta;
        fp.delta_lo = arm.fit.delta_lo;
        fp.delta_hi = arm.fit.delta_hi;
        fp.Y = arm.fit.Y;
        fp.mean_children = arm.mean_children;
        fp.mean_duration_s = arm.mean_duration_s;
        fp.per_day = static_cast<double>(arm.n_metaorders) / sessions;
        fp.cdf = size_cdf(obs, window.lo, window.hi);
        return std::pair{arm, fp};
      };

      std::cout << "\nbeta " << beta << ": G0 calibrated to " << params.G0
                << ", oracle delta " << std::fixed << std::setprecision(4) << oracle.fit.delta
                << " [" << oracle.fit.delta_lo << ", " << oracle.fit.delta_hi
                << "], oracle Y " << oracle.fit.Y << '\n'
                << std::defaultfloat;

      for (const auto f : {impact::FreqDist::Homogeneous, impact::FreqDist::PowerLaw}) {
        // --- the grid, for the pair search ---
        for (const std::int32_t n : ladder) {
          const auto [arm, fp] = evaluate(n, f, full);
          grid.row() << beta << (1.0 - beta) << n << study::freq_name(f) << oracle.fit.delta
                     << fp.delta << fp.delta_lo << fp.delta_hi << fp.Y
                     << (oracle.fit.delta != 0.0 ? fp.delta / oracle.fit.delta : 0.0)
                     << arm.fit.n_obs << arm.n_metaorders << fp.mean_children
                     << fp.mean_duration_s << fp.per_day;
          cells.push_back({beta, n, study::freq_name(f), oracle.fit.delta, fp});
        }

        // --- the published tuning step: pick N so that Y comes out at 1/2 ---
        constexpr double kTarget = 0.5;
        std::int32_t lo_n = 0;
        std::int32_t hi_n = 0;
        double lo_y = 0.0;
        double hi_y = 0.0;
        std::int32_t closest_n = ladder.front();
        double closest_gap = std::numeric_limits<double>::infinity();
        for (const std::int32_t n : ladder) {
          const double y = evaluate(n, f, quick).second.Y;
          if (std::abs(y - kTarget) < closest_gap) {
            closest_gap = std::abs(y - kTarget);
            closest_n = n;
          }
          if (lo_n != 0 && hi_n == 0 && (lo_y - kTarget) * (y - kTarget) <= 0.0) {
            hi_n = n;
            hi_y = y;
          }
          if (hi_n == 0) {
            lo_n = n;
            lo_y = y;
          }
        }

        bool bracketed = hi_n != 0;
        std::int32_t tuned_n = closest_n;
        if (bracketed) {
          // Bisect on integer N inside the bracket.
          std::int32_t a = lo_n;
          std::int32_t b = hi_n;
          double fa = lo_y - kTarget;
          while (b - a > 1) {
            const std::int32_t mid = a + (b - a) / 2;
            const double fm = evaluate(mid, f, quick).second.Y - kTarget;
            if ((fa < 0.0) == (fm < 0.0)) {
              a = mid;
              fa = fm;
            } else {
              b = mid;
            }
          }
          tuned_n = std::abs(evaluate(a, f, quick).second.Y - kTarget) <=
                            std::abs(evaluate(b, f, quick).second.Y - kTarget)
                        ? a
                        : b;
        }
        (void)hi_y;

        const auto [tuned_arm, tuned_fp] = evaluate(tuned_n, f, full);
        tuned.row() << beta << (1.0 - beta) << study::freq_name(f) << oracle.fit.delta
                    << oracle.fit.Y << params.G0 << tuned_n << tuned_fp.Y << tuned_fp.delta
                    << tuned_fp.delta_lo << tuned_fp.delta_hi
                    << (oracle.fit.delta != 0.0 ? tuned_fp.delta / oracle.fit.delta : 0.0)
                    << bracketed;
        (void)tuned_arm;

        std::cout << "  " << std::left << std::setw(12) << study::freq_name(f) << std::right
                  << " Y = 1/2 at N = " << std::setw(4) << tuned_n
                  << (bracketed ? " (bracketed)" : " (closest, Y never crosses 1/2)")
                  << ", Y = " << std::fixed << std::setprecision(3) << tuned_fp.Y
                  << ", delta = " << std::setprecision(4) << tuned_fp.delta << " ["
                  << tuned_fp.delta_lo << ", " << tuned_fp.delta_hi << "]  truth "
                  << oracle.fit.delta << "  ratio " << std::setprecision(3)
                  << (oracle.fit.delta != 0.0 ? tuned_fp.delta / oracle.fit.delta : 0.0)
                  << std::defaultfloat << '\n';
      }
    }

    // --- the pair search ---
    struct Match {
      const Cell* a = nullptr;
      const Cell* b = nullptr;
      double ks = 0.0;
      double truth_ratio = 0.0;
      double bars_apart = 0.0;  ///< |delta_a - delta_b| in units of the narrower error bar
    };

    // How close two reported exponents have to be before an analyst would call
    // them the same number is a judgement, and the answer depends on it, so the
    // whole curve is reported rather than one cut. `bars` is the separation of
    // the two point estimates measured in the narrower of the two 95% half
    // widths: 0 is identical, 2 is roughly "the intervals barely overlap".
    const auto search = [&](const double bars) {
      std::vector<Match> found;
      for (std::size_t i = 0; i < cells.size(); ++i) {
        for (std::size_t j = i + 1; j < cells.size(); ++j) {
          const Cell& a = cells[i];
          const Cell& b = cells[j];
          if (a.beta == b.beta) {
            continue;  // the point is two DIFFERENT markets
          }
          const double bar_a = 0.5 * (a.seen.delta_hi - a.seen.delta_lo);
          const double bar_b = 0.5 * (b.seen.delta_hi - b.seen.delta_lo);
          const double narrower = std::min(bar_a, bar_b);
          const double apart = std::abs(a.seen.delta - b.seen.delta);
          if (!(narrower > 0.0) || apart > bars * narrower) {
            continue;
          }
          if (!(a.seen.Y > 0.0) || !(b.seen.Y > 0.0)) {
            continue;
          }
          if (std::abs(std::log(a.seen.Y / b.seen.Y)) > 0.05) {
            continue;
          }
          if (relative_gap(a.seen.mean_children, b.seen.mean_children) > 0.05) {
            continue;
          }
          if (relative_gap(a.seen.mean_duration_s, b.seen.mean_duration_s) > 0.10) {
            continue;
          }
          if (relative_gap(a.seen.per_day, b.seen.per_day) > 0.10) {
            continue;
          }
          const double ks = ks_distance(a.seen.cdf, b.seen.cdf);
          if (ks > 0.02) {
            continue;
          }
          const double ratio = a.oracle_delta > b.oracle_delta
                                   ? a.oracle_delta / b.oracle_delta
                                   : b.oracle_delta / a.oracle_delta;
          found.push_back({&a, &b, ks, ratio, apart / narrower});
        }
      }
      std::sort(found.begin(), found.end(),
                [](const Match& x, const Match& y) { return x.truth_ratio > y.truth_ratio; });
      return found;
    };

    study::Table strictness({"bars_apart_allowed", "n_pairs", "max_truth_ratio"});
    std::cout << "\n=== how far apart can two true exponents be, for the same anonymous "
                 "output? ===\n"
              << "agreement required   pairs   widest true ratio\n";
    for (const double bars : {0.25, 0.5, 1.0, 1.5, 2.0, 3.0}) {
      const auto found = search(bars);
      const double widest = found.empty() ? 1.0 : found.front().truth_ratio;
      strictness.row() << bars << static_cast<std::int64_t>(found.size()) << widest;
      std::cout << std::fixed << std::setprecision(2) << "within " << bars
                << " error bars   " << std::setw(6) << found.size() << "   "
                << std::setprecision(3) << widest << '\n';
    }
    std::cout << std::defaultfloat;

    constexpr double kReportedBars = 1.0;
    const auto matches = search(kReportedBars);

    study::Table pairs({"rank", "beta_a", "n_traders_a", "freq_a", "oracle_delta_a", "delta_a",
                        "delta_lo_a", "delta_hi_a", "Y_a", "mean_children_a", "per_day_a",
                        "beta_b", "n_traders_b", "freq_b", "oracle_delta_b", "delta_b",
                        "delta_lo_b", "delta_hi_b", "Y_b", "mean_children_b", "per_day_b",
                        "ks_size_distribution", "truth_ratio", "bars_apart"});
    const std::size_t keep = std::min<std::size_t>(matches.size(), 50);
    for (std::size_t k = 0; k < keep; ++k) {
      const Match& m = matches[k];
      pairs.row() << static_cast<std::int64_t>(k + 1) << m.a->beta << m.a->n_traders
                  << m.a->freq << m.a->oracle_delta << m.a->seen.delta << m.a->seen.delta_lo
                  << m.a->seen.delta_hi << m.a->seen.Y << m.a->seen.mean_children
                  << m.a->seen.per_day << m.b->beta << m.b->n_traders << m.b->freq
                  << m.b->oracle_delta << m.b->seen.delta << m.b->seen.delta_lo
                  << m.b->seen.delta_hi << m.b->seen.Y << m.b->seen.mean_children
                  << m.b->seen.per_day << m.ks << m.truth_ratio << m.bars_apart;
    }

    std::cout << "\n=== closest pairs at a separation of " << kReportedBars
              << " error bars ===\n"
              << matches.size()
              << " pairs agree on the fitted exponent to within one error bar and also on "
                 "the\nprefactor, the size distribution, the mean child count, the duration "
                 "and the\nmetaorder count per session.\n";
    if (!matches.empty()) {
      const Match& m = matches.front();
      std::cout << "widest separation in the truth:\n"
                << std::fixed << std::setprecision(4)
                << "  beta " << m.a->beta << ", N = " << m.a->n_traders << " (" << m.a->freq
                << "): truth " << m.a->oracle_delta << ", reported " << m.a->seen.delta << " ["
                << m.a->seen.delta_lo << ", " << m.a->seen.delta_hi << "], Y " << m.a->seen.Y
                << '\n'
                << "  beta " << m.b->beta << ", N = " << m.b->n_traders << " (" << m.b->freq
                << "): truth " << m.b->oracle_delta << ", reported " << m.b->seen.delta << " ["
                << m.b->seen.delta_lo << ", " << m.b->seen.delta_hi << "], Y " << m.b->seen.Y
                << '\n'
                << "  size-distribution KS distance " << m.ks << ", true exponents differ by a "
                << "factor of " << std::setprecision(3) << m.truth_ratio << '\n'
                << std::defaultfloat;
    }

    strictness.write(out_dir / "identification_strictness.csv");
    grid.write(out_dir / "identification_grid.csv");
    tuned.write(out_dir / "prefactor_tuning.csv");
    pairs.write(out_dir / "identification_pairs.csv");
    std::cout << "\nwrote identification_grid.csv (" << grid.size()
              << " rows), prefactor_tuning.csv (" << tuned.size()
              << " rows), identification_pairs.csv (" << pairs.size() << " rows)\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_identification failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
