// Is the attenuation an artefact of sign-only impact?
//
// With psi = 0 a metaorder's price effect depends on how many child orders it
// sent and not on how big they were, while the square-root law is written
// against a volume ratio. That mismatch is what attenuates the oracle exponent
// (notes/findings.md s2a), and it is fair to ask whether the whole measurement
// story is a consequence of that one modelling choice. So the study is run
// again with psi = 1, where impact does scale with size and the mismatch is
// gone, and the two are reported side by side.
//
// Usage: run_psi [n_days] [n_boot] [out_dir]

#include "study.hpp"

#include <impact/sim/propagator.hpp>

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <vector>

int main(int argc, char** argv) {
  try {
    const std::int32_t n_days = argc > 1 ? std::atoi(argv[1]) : 40;
    const std::int32_t n_boot = argc > 2 ? std::atoi(argv[2]) : 150;
    const std::filesystem::path out_dir = argc > 3 ? argv[3] : "results";
    std::filesystem::create_directories(out_dir);

    impact::sim::PropagatorParams base;
    base.n_days = n_days;
    base.seed = 7;

    impact::MappingParams mapping;
    mapping.n_traders = 20;
    mapping.seed = 99;

    study::Table table({"psi", "volumes", "beta", "one_minus_beta", "arm", "delta", "delta_lo",
                        "delta_hi", "Y", "oracle_delta", "ratio_to_oracle", "n_obs", "n_days",
                        "n_metaorders", "mean_children", "window_lo", "window_hi"});

    std::cout << " psi  volumes      beta |      oracle delta       |  reconstructed delta    "
                 "|  ratio\n";

    for (const double psi : {0.0, 1.0}) {
      for (const double vol_sd : {0.0, 1.0}) {
        const char* regime = vol_sd == 0.0 ? "equal" : "lognormal";
        for (const double beta : {0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8}) {
          auto params = base;
          params.beta = beta;
          params.psi = psi;
          params.vol_log_sd = vol_sd;

          const impact::Tape tape = impact::sim::simulate(params);
          const auto days = impact::day_stats(tape);

          const auto oracle_mo = impact::oracle_metaorders(tape);
          const auto oracle_obs = impact::measure(oracle_mo, days, {});
          const auto ids = impact::assign_trader_ids(tape, mapping);
          const auto recon_mo = impact::reconstruct(tape, ids, mapping);
          const auto recon_obs = impact::measure(recon_mo, days, {});

          const study::Window window = study::matched_window(oracle_obs, recon_obs);
          impact::FitConfig cfg;
          cfg.n_bins = 12;
          cfg.n_boot = n_boot;
          cfg.seed = 3;
          cfg.x_min = window.lo;
          cfg.x_max = window.hi;

          const study::Arm oracle = study::summarise(oracle_obs, oracle_mo, cfg);
          const study::Arm recon = study::summarise(recon_obs, recon_mo, cfg);
          const double ratio =
              oracle.fit.delta != 0.0 ? recon.fit.delta / oracle.fit.delta : 0.0;

          for (const auto& [name, arm] :
               {std::pair{"oracle", oracle}, std::pair{"reconstructed", recon}}) {
            table.row() << psi << regime << beta << (1.0 - beta) << name << arm.fit.delta
                        << arm.fit.delta_lo << arm.fit.delta_hi << arm.fit.Y
                        << oracle.fit.delta
                        << (oracle.fit.delta != 0.0 ? arm.fit.delta / oracle.fit.delta : 0.0)
                        << arm.fit.n_obs << arm.fit.n_days << arm.n_metaorders
                        << arm.mean_children << window.lo << window.hi;
          }

          std::cout << std::fixed << std::setprecision(1) << " " << psi << "   " << std::left
                    << std::setw(12) << regime << std::right << std::setprecision(2) << beta
                    << " | " << std::setprecision(4) << oracle.fit.delta << " ["
                    << oracle.fit.delta_lo << "," << oracle.fit.delta_hi << "] | "
                    << recon.fit.delta << " [" << recon.fit.delta_lo << ","
                    << recon.fit.delta_hi << "] | " << std::setprecision(3) << ratio << '\n';
        }
      }
    }

    table.write(out_dir / "psi.csv");
    std::cout << std::defaultfloat << "\nwrote " << (out_dir / "psi.csv").string() << " ("
              << table.size() << " rows)\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_psi failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
