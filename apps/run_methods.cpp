// All five published ways of grouping anonymous flow, scored against one truth.
//
// Until now the study tested the synthetic-trader-ID mapping of 2503.18199 and
// the identity shuffle of 2502.16246. Three more exist: the size-informed proxy
// of 2509.05065, the dominant-side runs of 2606.24019, and the parameter grid
// search of 2602.19590. Nobody can rank them on real data, because real data
// has no labels. Here they all read the same tape and the answer is known.
//
// The second half reproduces Goliath & Gebbie's tension with a ground truth in
// hand. They report that reconstruction settings tuned to reproduce metaorder
// impact conflict with settings tuned to reproduce order splitting, and cannot
// say which is wrong. So: search each method's parameters under both criteria,
// and report the exponent each selection delivers against the truth.
//
// Usage: run_methods [n_days] [n_boot] [out_dir]

#include "methods.hpp"
#include "study.hpp"

#include <impact/grouping.hpp>
#include <impact/stylized.hpp>
#include <impact/sim/latent_book.hpp>
#include <impact/sim/propagator.hpp>

#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <string>
#include <vector>


int main(int argc, char** argv) {
  try {
    const std::int32_t n_days = argc > 1 ? std::atoi(argv[1]) : 40;
    const std::int32_t n_boot = argc > 2 ? std::atoi(argv[2]) : 150;
    const std::filesystem::path out_dir = argc > 3 ? argv[3] : "results";
    std::filesystem::create_directories(out_dir);

    study::Table table({"simulator", "method", "settings", "delta", "delta_lo", "delta_hi", "Y",
                        "oracle_delta", "ratio_to_oracle", "gamma", "mu", "lmf_residual",
                        "impact_loss", "splitting_loss", "comparable", "own_x_lo", "own_x_hi",
                        "n_metaorders", "mean_children", "window_lo", "window_hi"});
    study::Table picks({"simulator", "criterion", "method", "settings", "delta", "delta_lo",
                        "delta_hi", "Y", "oracle_delta", "ratio_to_oracle", "lmf_residual"});

    const auto markets = methods::markets(n_days, 7);

    for (const auto& market : markets) {
      const methods::Evaluation ev = methods::evaluate(market, n_boot);
      const study::Arm& oracle = ev.oracle;
      const impact::LmfCheck& oracle_lmf = ev.oracle_lmf;
      const study::Window& window = ev.window;

      std::cout << "\n=== " << market.name << " ===\n"
                << "truth: delta " << std::fixed << std::setprecision(4) << oracle.fit.delta
                << " [" << oracle.fit.delta_lo << ", " << oracle.fit.delta_hi << "], Y "
                << oracle.fit.Y << ", gamma " << oracle_lmf.gamma << ", mu " << oracle_lmf.mu
                << " (splitting relation off by " << oracle_lmf.residual << ")\n"
                << std::defaultfloat
                << "\nmethod          settings                   delta            ratio   "
                   "lmf residual\n";

      table.row() << market.name << "oracle" << "true labels" << oracle.fit.delta
                  << oracle.fit.delta_lo << oracle.fit.delta_hi << oracle.fit.Y
                  << oracle.fit.delta << 1.0 << oracle_lmf.gamma << oracle_lmf.mu
                  << oracle_lmf.residual << 0.0 << std::abs(oracle_lmf.residual) << true
                  << ev.oracle_x_lo << ev.oracle_x_hi
                  << oracle.n_metaorders << oracle.mean_children << window.lo << window.hi;

      const std::vector<methods::Scored>& scored = ev.scored;

      for (const auto& s : scored) {
        const double ratio =
            oracle.fit.delta != 0.0 ? s.arm.fit.delta / oracle.fit.delta : 0.0;
        table.row() << market.name << s.candidate.method << s.candidate.settings
                    << s.arm.fit.delta << s.arm.fit.delta_lo << s.arm.fit.delta_hi
                    << s.arm.fit.Y << oracle.fit.delta << ratio << s.lmf.gamma << s.lmf.mu
                    << s.lmf.residual << s.impact_loss << s.splitting_loss << s.comparable
                    << s.own_x_lo << s.own_x_hi << s.arm.n_metaorders << s.arm.mean_children
                    << window.lo << window.hi;
        std::cout << std::left << std::setw(16) << s.candidate.method << std::setw(26)
                  << s.candidate.settings << std::right << std::fixed << std::setprecision(4);
        if (s.comparable) {
          std::cout << s.arm.fit.delta << " [" << s.arm.fit.delta_lo << ","
                    << s.arm.fit.delta_hi << "]  " << std::setprecision(3) << std::setw(6)
                    << ratio << "   " << std::setw(7) << s.lmf.residual << '\n';
        } else {
          std::cout << std::setprecision(2) << std::scientific << "  sizes "
                    << s.own_x_lo << " to " << s.own_x_hi << ", no overlap with the window"
                    << std::defaultfloat << '\n';
        }
      }

      // --- the two criteria, and what each one selects ---
      for (const auto& [criterion, loss] :
           {std::pair<std::string, double methods::Scored::*>{"impact_facts", &methods::Scored::impact_loss},
            std::pair<std::string, double methods::Scored::*>{"order_splitting",
                                                     &methods::Scored::splitting_loss}}) {
        const methods::Scored* best = nullptr;
        for (const auto& s : scored) {
          if (!s.comparable) {
            continue;
          }
          if (best == nullptr || s.*loss < best->*loss) {
            best = &s;
          }
        }
        if (best == nullptr) {
          continue;
        }
        const double ratio =
            oracle.fit.delta != 0.0 ? best->arm.fit.delta / oracle.fit.delta : 0.0;
        picks.row() << market.name << criterion << best->candidate.method
                    << best->candidate.settings << best->arm.fit.delta
                    << best->arm.fit.delta_lo << best->arm.fit.delta_hi << best->arm.fit.Y
                    << oracle.fit.delta << ratio << best->lmf.residual;
        std::cout << "\nchosen by " << std::left << std::setw(16) << criterion << ": "
                  << best->candidate.method << " " << best->candidate.settings
                  << " -> delta " << std::fixed << std::setprecision(4) << best->arm.fit.delta
                  << " against a truth of " << oracle.fit.delta << " (ratio "
                  << std::setprecision(3) << ratio << ")" << std::defaultfloat;
      }
      std::cout << '\n';
    }

    table.write(out_dir / "methods.csv");
    picks.write(out_dir / "method_selection.csv");
    std::cout << "\nwrote methods.csv (" << table.size() << " rows) and method_selection.csv ("
              << picks.size() << " rows)\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_methods failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
