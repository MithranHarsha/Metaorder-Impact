// Simulator B: does the reconstruction bias survive a change of mechanism?
//
// Everything measured so far lives in a propagator market, where impact is
// imposed through a decay kernel and the exponent is 1 - beta by construction.
// A bias measured only there could be an interaction with that construction. In
// a latent order book the square root is not a parameter: it comes out of
// locally linear latent liquidity, so delta_true = 1/2 and cannot be tuned.
// That makes this a point test rather than a sweep.
//
// Both tapes are built from the SAME order flow - same generator, same seed, so
// the same times, signs, sizes and true labels - and differ only in how that
// flow is priced. Anything that moves between the two columns is the mechanism.
//
// Usage: run_latent [n_days] [n_boot] [out_dir]

#include "study.hpp"

#include <impact/sim/latent_book.hpp>
#include <impact/sim/propagator.hpp>
#include <impact/version.hpp>

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct ArmRow {
  std::string simulator;
  std::string arm;
  std::int32_t n_traders = 0;
  std::string freq;
  study::Arm result;
};

/// Oracle, Algorithm 2 at a ladder of N, and the identity shuffle - all on one
/// tape, all fitted over the window where the oracle and the baseline
/// reconstruction overlap.
std::vector<ArmRow> measure_all(const std::string& simulator, const impact::Tape& tape,
                                const std::int32_t n_boot, const std::uint64_t mapping_seed,
                                study::Window* window_out) {
  const auto days = impact::day_stats(tape);
  const auto oracle_mo = impact::oracle_metaorders(tape);
  const auto oracle_obs = impact::measure(oracle_mo, days, {});

  impact::MappingParams baseline;
  baseline.n_traders = 20;
  baseline.seed = mapping_seed;
  const auto baseline_ids = impact::assign_trader_ids(tape, baseline);
  const auto baseline_mo = impact::reconstruct(tape, baseline_ids, baseline);
  const auto baseline_obs = impact::measure(baseline_mo, days, {});

  const study::Window window = study::matched_window(oracle_obs, baseline_obs);
  if (window_out != nullptr) {
    *window_out = window;
  }

  impact::FitConfig cfg;
  cfg.n_bins = 12;
  cfg.n_boot = n_boot;
  cfg.seed = 3;
  cfg.x_min = window.lo;
  cfg.x_max = window.hi;

  std::vector<ArmRow> rows;
  rows.push_back({simulator, "oracle", 0, "n/a", study::summarise(oracle_obs, oracle_mo, cfg)});

  for (const std::int32_t n : {4, 10, 20, 40, 100}) {
    for (const auto f : {impact::FreqDist::Homogeneous, impact::FreqDist::PowerLaw}) {
      auto mapping = baseline;
      mapping.n_traders = n;
      mapping.freq = f;
      const auto ids = impact::assign_trader_ids(tape, mapping);
      const auto mo = impact::reconstruct(tape, ids, mapping);
      rows.push_back({simulator, "reconstructed", n, study::freq_name(f),
                      study::fit_arm(mo, days, cfg)});
    }
  }

  // The identity shuffle has no free N: the owners and their trade counts are
  // the real ones, only who did what is permuted.
  std::int32_t n_labels = 0;
  const auto shuffled = impact::shuffled_true_labels(tape, mapping_seed + 1, &n_labels);
  impact::MappingParams shuffle_params = baseline;
  shuffle_params.n_traders = n_labels;
  const auto shuffle_mo = impact::reconstruct(tape, shuffled, shuffle_params);
  rows.push_back({simulator, "identity_shuffle", n_labels, "true", study::fit_arm(shuffle_mo, days, cfg)});

  return rows;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const std::int32_t n_days = argc > 1 ? std::atoi(argv[1]) : 100;
    const std::int32_t n_boot = argc > 2 ? std::atoi(argv[2]) : 150;
    const std::filesystem::path out_dir = argc > 3 ? argv[3] : "results";
    std::filesystem::create_directories(out_dir);

    impact::sim::FlowParams flow = impact::sim::default_latent_flow();
    flow.n_days = n_days;
    flow.seed = 7;

    // --- Simulator B: the latent order book. ---
    impact::sim::LatentBookParams book;
    book.flow = flow;
    impact::sim::LatentBookSummary book_summary;
    std::cout << "simulating the latent order book (" << n_days << " sessions)...\n";
    const impact::Tape tape_b = impact::sim::simulate(book, &book_summary);

    std::cout << "  trades                " << book_summary.flow.n_trades << '\n'
              << "  metaorders            " << book_summary.flow.n_metaorders << '\n'
              << "  child share of flow   " << book_summary.flow.child_fraction << '\n'
              << "  books solved          " << book_summary.n_groups << '\n'
              << "  diffusion steps       " << book_summary.book_steps << '\n'
              << "  single-trade impact   " << book_summary.single_trade_impact << '\n'
              << "  largest impact        " << book_summary.largest_impact << '\n'
              << "  largest 1-trade return " << book_summary.max_abs_log_return << '\n'
              << "  held share of peak    " << book_summary.permanent_share << '\n';

    // --- Simulator A on the SAME flow, for the mechanism comparison. ---
    impact::sim::PropagatorParams prop;
    prop.beta = 0.5;  // 1 - beta = 1/2, the exponent the latent book gives structurally
    prop.trade_rate = flow.trade_rate;
    prop.metaorder_rate = flow.metaorder_rate;
    prop.child_tail_mu = flow.child_tail_mu;
    prop.child_min = flow.child_min;
    prop.child_max = flow.child_max;
    prop.phi_min = flow.phi_min;
    prop.phi_max = flow.phi_max;
    prop.child_schedule = flow.child_schedule;
    prop.vol_log_mean = flow.vol_log_mean;
    prop.vol_log_sd = flow.vol_log_sd;
    prop.n_days = flow.n_days;
    prop.seconds_per_day = flow.seconds_per_day;
    prop.seed = flow.seed;
    std::cout << "simulating the propagator on the same flow...\n";
    const impact::Tape tape_a = impact::sim::simulate(prop);

    study::Window window_a;
    study::Window window_b;
    auto rows = measure_all("propagator", tape_a, n_boot, 99, &window_a);
    const auto rows_b = measure_all("latent_book", tape_b, n_boot, 99, &window_b);
    rows.insert(rows.end(), rows_b.begin(), rows_b.end());

    double oracle_a = 0.0;
    double oracle_b = 0.0;
    for (const auto& r : rows) {
      if (r.arm != "oracle") {
        continue;
      }
      (r.simulator == "propagator" ? oracle_a : oracle_b) = r.result.fit.delta;
    }

    std::cout << "\n=== same order flow, two price mechanisms ===\n"
              << "fit windows: propagator [" << window_a.lo << ", " << window_a.hi
              << "], latent book [" << window_b.lo << ", " << window_b.hi << "]\n\n"
              << "simulator    arm                 N      F             delta              ratio\n";
    for (const auto& r : rows) {
      const double truth = r.simulator == "propagator" ? oracle_a : oracle_b;
      std::cout << std::left << std::setw(13) << r.simulator << std::setw(18) << r.arm
                << std::right << std::setw(7) << r.n_traders << "  " << std::left
                << std::setw(12) << r.freq << std::right << std::fixed << std::setprecision(4)
                << r.result.fit.delta << " [" << r.result.fit.delta_lo << ", "
                << r.result.fit.delta_hi << "]  " << std::setprecision(3)
                << (truth > 0.0 ? r.result.fit.delta / truth : 0.0) << '\n';
    }
    std::cout << std::defaultfloat
              << "\nthe latent book fixes delta_true = 1/2 structurally; its oracle arm measures "
              << oracle_b << " on this tape\n";

    study::Table table({"simulator", "arm", "n_traders", "freq", "delta", "delta_lo", "delta_hi",
                        "Y", "Y_lo", "Y_hi", "oracle_delta", "ratio_to_oracle", "n_obs",
                        "n_days", "n_metaorders", "mean_children", "mean_duration_s",
                        "window_lo", "window_hi"});
    for (const auto& r : rows) {
      const double truth = r.simulator == "propagator" ? oracle_a : oracle_b;
      const study::Window& w = r.simulator == "propagator" ? window_a : window_b;
      table.row() << r.simulator << r.arm << r.n_traders << r.freq << r.result.fit.delta
                  << r.result.fit.delta_lo << r.result.fit.delta_hi << r.result.fit.Y
                  << r.result.fit.Y_lo << r.result.fit.Y_hi << truth
                  << (truth > 0.0 ? r.result.fit.delta / truth : 0.0) << r.result.fit.n_obs
                  << r.result.fit.n_days << r.result.n_metaorders << r.result.mean_children
                  << r.result.mean_duration_s << w.lo << w.hi;
    }
    table.write(out_dir / "latent.csv");
    std::cout << "wrote " << (out_dir / "latent.csv").string() << " (" << table.size()
              << " rows)\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_latent failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
